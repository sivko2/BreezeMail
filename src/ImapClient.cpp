#include "ImapClient.h"

#include "Mime.h"
#include "SecureMemory.h"

#include <QLocale>
#include <QTimeZone>

#include <algorithm>
#include <memory>

// Largest mail that is loaded, in bytes
static const qint64 MAX_LITERAL = 100LL * 1024 * 1024;
// Longest line that is accepted, in bytes
static const qsizetype MAX_LINE = 16 * 1024 * 1024;
// Time without any data from the server until a command fails, in milliseconds
static const int COMMAND_TIMEOUT_MS = 180000;
// Largest number of folders whose unread mails are counted
static const int MAX_COUNTED_FOLDERS = 60;
// Longest name of a new folder, in characters
static const qsizetype MAX_FOLDER_NAME = 100;
// Values read for the message list
static const char *const HEADER_ITEMS = " (UID FLAGS RFC822.SIZE INTERNALDATE BODY.PEEK[HEADER.FIELDS (FROM TO SUBJECT DATE CONTENT-TYPE)])";

/*
 * Recognizes the purpose of a folder.
 *
 * Parameters:
 * - path: Folder path.
 * - name: Readable name.
 * - flags: Attributes given by the server (RFC 6154).
 *
 * Returns: Purpose.
 */
static MailFolder::Role folderRole(const QByteArray &path, const QString &name, const QList<ImapToken> &flags)
{
    if (path.compare("INBOX", Qt::CaseInsensitive) == 0)
    {
        return MailFolder::Inbox;
    }

    for (const ImapToken &flag : flags)
    {
        if (flag.is("\\Sent"))
        {
            return MailFolder::Sent;
        }

        if (flag.is("\\Drafts"))
        {
            return MailFolder::Drafts;
        }

        if (flag.is("\\Trash"))
        {
            return MailFolder::Trash;
        }

        if (flag.is("\\Junk"))
        {
            return MailFolder::Junk;
        }

        if (flag.is("\\Archive"))
        {
            return MailFolder::Archive;
        }
    }

    // Servers that do not tell: usual names
    static const QHash<QString, MailFolder::Role> names =
    {
        { QStringLiteral("sent"), MailFolder::Sent }, { QStringLiteral("sent items"), MailFolder::Sent },
        { QStringLiteral("sent messages"), MailFolder::Sent }, { QStringLiteral("sent mail"), MailFolder::Sent },
        { QStringLiteral("drafts"), MailFolder::Drafts }, { QStringLiteral("trash"), MailFolder::Trash },
        { QStringLiteral("deleted items"), MailFolder::Trash }, { QStringLiteral("deleted messages"), MailFolder::Trash },
        { QStringLiteral("junk"), MailFolder::Junk }, { QStringLiteral("junk e-mail"), MailFolder::Junk },
        { QStringLiteral("spam"), MailFolder::Junk }, { QStringLiteral("archive"), MailFolder::Archive }
    };

    return names.value(name.toLower(), MailFolder::Ordinary);
}

/*
 * Writes identifiers for a command.
 *
 * Parameters:
 * - uids: Mails.
 *
 * Returns: Identifiers separated by commas.
 */
static QByteArray uidSet(const QList<quint32> &uids)
{
    QByteArrayList texts;

    for (quint32 uid : uids)
    {
        texts.append(QByteArray::number(uid));
    }

    return texts.join(',');
}

ImapClient::ImapClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_connection(settings_ptr, resolver_ptr)
    , m_scan(0)
    , m_running(false)
    , m_greeted(false)
    , m_ready(false)
    , m_failing(false)
    , m_serial(0)
    , m_tag(0)
    , m_exists(0)
    , m_inboxNext(0)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(COMMAND_TIMEOUT_MS);
    connect(&m_timeout, &QTimer::timeout, this, [this]()
    {
        fail(tr("%1 does not answer.").arg(m_account.imapHost));
    });
    connect(&m_connection, &MailConnection::received, this, &ImapClient::readResponses);
    connect(&m_connection, &MailConnection::failed, this, [this](const QString &error)
    {
        fail(error);
    });
    connect(&m_connection, &MailConnection::ready, this, [this]()
    {
        // After STARTTLS there is no second greeting
        if (m_greeted)
        {
            askCapabilities();
        }
        else
        {
            m_timeout.start();
        }
    });
}

void ImapClient::open(const MailAccount &account)
{
    // Views waiting for a mail have to learn that the old connection is gone
    m_failing = true;
    const QQueue<Command> waiting = m_queue;
    close();

    for (const Command &command : waiting)
    {
        if (command.done)
        {
            command.done(false, tr("The connection was renewed."));
        }
    }

    m_queue.clear();
    m_failing = false;
    m_account = account;
    m_connection.open(account.imapHost, account.imapPort, account.imapSecurity == MailAccount::StartTls);
}

void ImapClient::close()
{
    ++m_serial;
    m_timeout.stop();

    if (m_ready)
    {
        m_connection.send("Z LOGOUT\r\n");
    }

    m_connection.close();
    m_queue.clear();
    m_folders.clear();
    m_capabilities.clear();
    m_selected.clear();
    m_running = false;
    m_greeted = false;
    m_ready = false;
    m_scan = 0;
    m_exists = 0;
    m_open.clear();
    SecureMemory::wipe(m_buffer);
    SecureMemory::wipe(m_account.password);
}

bool ImapClient::isReady() const
{
    return m_ready;
}

const QList<MailFolder> &ImapClient::folders() const
{
    return m_folders;
}

QByteArray ImapClient::folderFor(MailFolder::Role role) const
{
    for (const MailFolder &folder : m_folders)
    {
        if (folder.role == role && folder.selectable)
        {
            return folder.path;
        }
    }

    return QByteArray();
}

QVariantMap ImapClient::securityInfo() const
{
    return m_connection.securityInfo();
}

void ImapClient::fetchNewest(const QByteArray &folder, int count,
                             const std::function<void(bool, const QString &, const QList<MailHeader> &, int)> &callback)
{
    // The number of mails is known after the selection only
    select(folder, true, [this, folder, count, callback](bool ok, const QString &message)
    {
        const int total = m_exists;

        if (!ok || total == 0)
        {
            callback(ok, message, QList<MailHeader>(), 0);

            return;
        }

        // Commands queued in the meantime may have selected another folder
        select(folder);
        const QByteArray range = QByteArray::number(qMax(1, total - count + 1)) + ':' + QByteArray::number(total);
        fetchHeaders("FETCH " + range, [callback, total](bool fetched, const QString &text, const QList<MailHeader> &headers)
        {
            callback(fetched, text, headers, total);
        });
    });
}

void ImapClient::search(const QByteArray &folder, const QString &text, int limit,
                        const std::function<void(bool, const QString &, const QList<MailHeader> &, int)> &callback)
{
    select(folder);
    auto uids_ptr = std::make_shared<QList<quint32>>();
    const QByteArray bytes = text.simplified().toUtf8();
    const bool ascii = std::all_of(bytes.begin(), bytes.end(), [](char character)
    {
        return static_cast<quint8>(character) < 0x80;
    });
    QByteArrayList pieces { ascii ? QByteArray("UID SEARCH UNDELETED TEXT ") : QByteArray("UID SEARCH CHARSET UTF-8 UNDELETED TEXT ") };
    appendText(pieces, bytes);

    queue(pieces, [this, folder, uids_ptr, limit, callback](bool ok, const QString &message)
    {
        const int total = static_cast<int>(uids_ptr->size());

        if (!ok || total == 0)
        {
            callback(ok, message, QList<MailHeader>(), 0);

            return;
        }

        std::sort(uids_ptr->begin(), uids_ptr->end(), std::greater<quint32>());
        QByteArrayList set;

        for (int i = 0; i < qMin(limit, total); ++i)
        {
            set.append(QByteArray::number(uids_ptr->at(i)));
        }

        select(folder);
        fetchHeaders("UID FETCH " + set.join(','), [callback, total](bool fetched, const QString &text, const QList<MailHeader> &headers)
        {
            callback(fetched, text, headers, total);
        });
    },
    [uids_ptr](const QList<ImapToken> &tokens)
    {
        if (tokens.isEmpty() || !tokens.constFirst().is("SEARCH"))
        {
            return;
        }

        for (const ImapToken &token : tokens.mid(1))
        {
            const quint32 uid = token.text.toUInt();

            if (uid > 0)
            {
                uids_ptr->append(uid);
            }
        }
    });
}

void ImapClient::fetchHeaders(const QByteArray &command, const std::function<void(bool, const QString &, const QList<MailHeader> &)> &callback)
{
    auto headers_ptr = std::make_shared<QList<MailHeader>>();
    // Somebody with the user's own name is often another address of the user: the name alone does not tell which one
    const auto shownName = [own = m_account.name.simplified()](const MailAddress &address)
    {
        if (address.name.isEmpty())
        {
            return address.email;
        }

        return address.name.simplified().compare(own, Qt::CaseInsensitive) == 0
            ? QStringLiteral("%1 <%2>").arg(address.name, address.email) : address.name;
    };

    queue({ command + HEADER_ITEMS }, [headers_ptr, callback](bool ok, const QString &message)
    {
        std::sort(headers_ptr->begin(), headers_ptr->end(), [](const MailHeader &left, const MailHeader &right)
        {
            return left.uid > right.uid;
        });
        callback(ok, message, *headers_ptr);
    },
    [headers_ptr, shownName](const QList<ImapToken> &tokens)
    {
        if (tokens.size() < 3 || !tokens.at(1).is("FETCH"))
        {
            return;
        }

        MailHeader header;
        MailMessage message;
        QDateTime arrival;
        const QList<ImapToken> &items = tokens.at(2).items;

        for (qsizetype i = 0; i + 1 < items.size(); i += 2)
        {
            const ImapToken &value = items.at(i + 1);

            if (items.at(i).is("UID"))
            {
                header.uid = value.text.toUInt();
            }
            else if (items.at(i).is("RFC822.SIZE"))
            {
                header.size = value.text.toLongLong();
            }
            else if (items.at(i).is("INTERNALDATE"))
            {
                // " 7-Mar-2026 09:30:00 +0100"
                const QByteArray date = value.text.trimmed();
                const qsizetype space = date.lastIndexOf(' ');
                const QString local = QString::fromLatin1(date.left(space));
                arrival = QLocale::c().toDateTime(local, QStringLiteral("d-MMM-yyyy HH:mm:ss"));
                const int zone = date.mid(space + 1).toInt();
                arrival.setTimeZone(QTimeZone::fromSecondsAheadOfUtc((zone / 100) * 3600 + (zone % 100) * 60));
                arrival = arrival.toLocalTime();
            }
            else if (items.at(i).is("FLAGS"))
            {
                for (const ImapToken &flag : value.items)
                {
                    header.seen = header.seen || flag.is("\\Seen");
                    header.flagged = header.flagged || flag.is("\\Flagged");
                    header.answered = header.answered || flag.is("\\Answered");
                    header.deleted = header.deleted || flag.is("\\Deleted");
                }
            }
            else if (items.at(i).text.toUpper().startsWith("BODY["))
            {
                message = Mime::parseHeaders(value.text);
            }
        }

        // Flag changes made by other programs arrive in the same form, without identifier
        if (header.uid == 0 || header.deleted)
        {
            return;
        }

        if (!message.from.isEmpty())
        {
            header.fromEmail = message.from.constFirst().email;
            header.fromName = shownName(message.from.constFirst());
        }

        QStringList recipients;

        for (const MailAddress &address : std::as_const(message.to))
        {
            recipients.append(shownName(address));
        }

        header.to = recipients.join(QStringLiteral(", "));
        header.subject = message.subject;
        header.date = message.date.isValid() ? message.date : arrival;
        header.attachments = message.mixed;
        headers_ptr->append(header);
    });
}

void ImapClient::fetchMessage(const QByteArray &folder, quint32 uid,
                              const std::function<void(bool, const QString &, const QByteArray &)> &callback, qint64 limit)
{
    select(folder);
    const QByteArray part = limit > 0 ? "<0." + QByteArray::number(limit) + '>' : QByteArray();
    auto raw_ptr = std::make_shared<QByteArray>();

    queue({ "UID FETCH " + QByteArray::number(uid) + " (UID BODY.PEEK[]" + part + ')' }, [raw_ptr, callback](bool ok, const QString &message)
    {
        const bool found = ok && !raw_ptr->isEmpty();
        callback(found, ok && !found ? tr("The mail does not exist any more.") : message, *raw_ptr);
        SecureMemory::wipe(*raw_ptr);
    },
    [raw_ptr](const QList<ImapToken> &tokens)
    {
        if (tokens.size() < 3 || !tokens.at(1).is("FETCH"))
        {
            return;
        }

        const QList<ImapToken> &items = tokens.at(2).items;

        for (qsizetype i = 0; i + 1 < items.size(); i += 2)
        {
            if (items.at(i).text.toUpper().startsWith("BODY["))
            {
                *raw_ptr = items.at(i + 1).text;
            }
        }
    });
}

void ImapClient::setFlag(const QByteArray &folder, const QList<quint32> &uids, const QByteArray &flag, bool on, const DoneCallback &callback)
{
    storeFlag(folder, uidSet(uids), flag, on, callback);
}

void ImapClient::storeFlag(const QByteArray &folder, const QByteArray &uids, const QByteArray &flag, bool on, const DoneCallback &callback)
{
    select(folder);
    queue({ "UID STORE " + uids + (on ? " +FLAGS.SILENT (" : " -FLAGS.SILENT (") + flag + ')' }, callback);
}

void ImapClient::move(const QByteArray &folder, const QList<quint32> &uids, const QByteArray &target, const DoneCallback &callback)
{
    const bool canMove = m_capabilities.contains("MOVE");
    select(folder);
    QByteArrayList pieces { (canMove ? "UID MOVE " : "UID COPY ") + uidSet(uids) + ' ' };
    appendText(pieces, target);

    if (canMove)
    {
        queue(pieces, callback);

        return;
    }

    queue(pieces, [this, folder, uids, callback](bool ok, const QString &message)
    {
        if (ok)
        {
            remove(folder, uids, callback);
        }
        else
        {
            callback(false, message);
        }
    });
}

void ImapClient::remove(const QByteArray &folder, const QList<quint32> &uids, const DoneCallback &callback)
{
    const bool canExpunge = m_capabilities.contains("UIDPLUS");
    storeFlag(folder, uidSet(uids), "\\Deleted", true, [this, folder, uids, canExpunge, callback](bool ok, const QString &message)
    {
        // Without UIDPLUS the mail stays marked: EXPUNGE would also remove mails other programs marked
        if (!ok || !canExpunge)
        {
            callback(ok, message);

            return;
        }

        select(folder);
        queue({ "UID EXPUNGE " + uidSet(uids) }, callback);
    });
}

void ImapClient::append(const QByteArray &folder, const QByteArray &raw, const DoneCallback &callback)
{
    QByteArrayList pieces { "APPEND " };
    appendText(pieces, folder);
    pieces.last() += " (\\Seen) {" + QByteArray::number(raw.size()) + '}';
    pieces.append(raw);
    queue(pieces, callback);
}

void ImapClient::updateUnseen(const QByteArray &folder)
{
    // STATUS is not meant for the selected folder; its unread mails are searched instead
    const bool selected = folder == m_selected;
    const bool inbox = folder.compare("INBOX", Qt::CaseInsensitive) == 0;
    auto unseen_ptr = std::make_shared<int>(selected ? 0 : -1);
    QByteArrayList pieces { selected ? QByteArray("UID SEARCH UNSEEN UNDELETED") : QByteArray("STATUS ") };

    if (!selected)
    {
        appendText(pieces, folder);
        pieces.last() += " (UNSEEN UIDNEXT)";
    }

    queue(pieces, [this, folder, unseen_ptr](bool ok, const QString &)
    {
        for (MailFolder &item : m_folders)
        {
            if (ok && item.path == folder && *unseen_ptr >= 0 && item.unseen != *unseen_ptr)
            {
                item.unseen = *unseen_ptr;
                emit foldersChanged();
            }
        }
    },
    [this, inbox, selected, unseen_ptr](const QList<ImapToken> &tokens)
    {
        if (selected && !tokens.isEmpty() && tokens.constFirst().is("SEARCH"))
        {
            *unseen_ptr += static_cast<int>(tokens.size()) - 1;
        }

        if (selected || tokens.size() < 3 || !tokens.constFirst().is("STATUS"))
        {
            return;
        }

        const QList<ImapToken> &items = tokens.last().items;

        for (qsizetype i = 0; i + 1 < items.size(); i += 2)
        {
            const quint32 value = items.at(i + 1).text.toUInt();

            if (items.at(i).is("UNSEEN"))
            {
                *unseen_ptr = static_cast<int>(value);
            }
            else if (items.at(i).is("UIDNEXT") && inbox)
            {
                const bool isNew = m_inboxNext != 0 && value > m_inboxNext;
                m_inboxNext = value;

                if (isNew)
                {
                    emit newMail();
                }
            }
        }
    });
}

void ImapClient::checkInbox()
{
    const QByteArray inbox = folderFor(MailFolder::Inbox);

    if (!m_ready || inbox.isEmpty())
    {
        return;
    }

    // Selecting the inbox again tells about new mail like STATUS does for other folders
    if (m_selected == inbox)
    {
        select(inbox, true);
    }

    updateUnseen(inbox);
}

void ImapClient::adjustUnseen(const QByteArray &folder, int difference)
{
    for (MailFolder &item : m_folders)
    {
        if (item.path == folder)
        {
            item.unseen = qMax(0, item.unseen + difference);
            emit foldersChanged();
        }
    }
}

void ImapClient::queue(const QByteArrayList &pieces, const DoneCallback &done,
                       const std::function<void(const QList<ImapToken> &)> &untagged, bool selects)
{
    m_queue.enqueue({ pieces, untagged, done, selects });
    sendNext();
}

void ImapClient::select(const QByteArray &folder, bool again, const DoneCallback &done)
{
    if (m_selected == folder && !again)
    {
        return;
    }

    m_selected = folder;
    QByteArrayList pieces { "SELECT " };
    appendText(pieces, folder);

    queue(pieces, [this, folder, done](bool ok, const QString &message)
    {
        m_open = ok ? folder : QByteArray();

        // Commands that follow fail by themselves: no folder is selected then
        if (!ok && m_selected == folder)
        {
            m_selected.clear();
            m_exists = 0;
        }

        if (done)
        {
            done(ok, message);
        }
    },
    [this, folder](const QList<ImapToken> &tokens)
    {
        // "* OK [UIDNEXT 4392] Predicted next UID"
        if (tokens.size() > 1 && tokens.at(1).text.toUpper().startsWith("[UIDNEXT ")
            && folder.compare("INBOX", Qt::CaseInsensitive) == 0)
        {
            const quint32 next = tokens.at(1).text.mid(9).chopped(1).toUInt();
            const bool isNew = m_inboxNext != 0 && next > m_inboxNext;
            m_inboxNext = next;

            if (isNew)
            {
                emit newMail();
            }
        }
    }, true);
}

void ImapClient::sendNext()
{
    if (m_running || m_queue.isEmpty() || !m_greeted)
    {
        return;
    }

    m_running = true;
    Command &command = m_queue.head();
    QByteArray first = command.pieces.takeFirst();
    m_connection.send('B' + QByteArray::number(++m_tag) + ' ' + first + "\r\n");
    SecureMemory::wipe(first);
    m_timeout.start();
}

void ImapClient::readResponses()
{
    m_buffer += m_connection.receive();

    if (m_timeout.isActive())
    {
        m_timeout.start();
    }

    const int serial = m_serial;

    while (serial == m_serial)
    {
        const qsizetype lineEnd = m_scan > m_buffer.size() ? -1 : m_buffer.indexOf("\r\n", m_scan);

        if (lineEnd < 0)
        {
            if (m_buffer.size() - m_scan > MAX_LINE)
            {
                fail(tr("The answer of %1 cannot be read.").arg(m_account.imapHost));
            }

            return;
        }

        const qint64 literal = ImapParser::literalSize(m_buffer.mid(m_scan, lineEnd - m_scan));

        if (literal > MAX_LITERAL)
        {
            fail(tr("The mail is too large."));

            return;
        }

        if (literal >= 0)
        {
            // The response goes on after the literal
            m_scan = lineEnd + 2 + literal;

            continue;
        }

        const QByteArray response = m_buffer.left(lineEnd);
        m_buffer.remove(0, lineEnd + 2);
        m_scan = 0;
        handleResponse(response);
    }
}

void ImapClient::handleResponse(const QByteArray &response)
{
    if (response.startsWith('+'))
    {
        if (m_running && !m_queue.isEmpty() && !m_queue.head().pieces.isEmpty())
        {
            QByteArray piece = m_queue.head().pieces.takeFirst();
            m_connection.send(piece + "\r\n");
            SecureMemory::wipe(piece);
        }
        else
        {
            // Only an error message of a sign-in can get here: an empty answer ends it
            m_connection.send("\r\n");
        }

        return;
    }

    if (response.startsWith("* "))
    {
        const QList<ImapToken> tokens = ImapParser::parse(response.mid(2));

        if (tokens.isEmpty())
        {
            return;
        }

        if (!m_greeted)
        {
            const bool startTls = !m_connection.isEncrypted();

            // A signed-in state before encryption is an attack: nothing may be trusted
            if (tokens.constFirst().is("BYE") || !(tokens.constFirst().is("OK") || (tokens.constFirst().is("PREAUTH") && !startTls)))
            {
                fail(tr("%1 refuses the connection.").arg(m_account.imapHost));

                return;
            }

            m_greeted = true;

            if (startTls)
            {
                queue({ "STARTTLS" }, [this](bool ok, const QString &)
                {
                    if (!ok || !m_buffer.isEmpty())
                    {
                        fail(tr("%1 does not offer an encrypted connection.").arg(m_account.imapHost));

                        return;
                    }

                    m_connection.startTls();
                });
            }
            else
            {
                askCapabilities();
            }

            return;
        }

        if (tokens.size() > 1 && tokens.at(1).is("EXISTS"))
        {
            const int count = tokens.constFirst().text.toInt();
            const bool grew = count > m_exists && !m_open.isEmpty() && !(m_running && !m_queue.isEmpty() && m_queue.head().selects);
            m_exists = count;

            // A mail arrived since the folder was selected: without this it is counted, but missing in the list
            if (grew)
            {
                emit folderGrew(m_open);
            }
        }
        else if (tokens.size() > 1 && tokens.at(1).is("EXPUNGE"))
        {
            m_exists = qMax(0, m_exists - 1);
        }
        else if (tokens.constFirst().is("CAPABILITY"))
        {
            m_capabilities.clear();

            for (const ImapToken &token : tokens.mid(1))
            {
                m_capabilities.append(token.text.toUpper());
            }
        }

        if (m_running && !m_queue.isEmpty() && m_queue.head().untagged)
        {
            m_queue.head().untagged(tokens);
        }

        return;
    }

    // Tagged response: "B12 OK done"
    const QByteArray tag = 'B' + QByteArray::number(m_tag) + ' ';

    if (!m_running || m_queue.isEmpty() || !response.startsWith(tag))
    {
        return;
    }

    const QByteArray text = response.mid(tag.size());
    const bool ok = text.left(3).toUpper() == "OK ";
    QString message = QString::fromUtf8(text.mid(text.indexOf(' ') + 1)).left(300);

    // Leave out response codes like [AUTHENTICATIONFAILED]
    if (message.startsWith(QLatin1Char('[')))
    {
        message = message.mid(message.indexOf(QLatin1Char(']')) + 1).trimmed();
    }

    const Command command = m_queue.dequeue();
    m_running = false;
    m_timeout.stop();
    const int serial = m_serial;

    if (command.done)
    {
        command.done(ok, message);
    }

    if (serial == m_serial)
    {
        sendNext();
    }
}

void ImapClient::askCapabilities()
{
    m_capabilities.clear();
    queue({ "CAPABILITY" }, [this](bool, const QString &)
    {
        signIn();
    });
}

void ImapClient::signIn()
{
    // The password is never sent without encryption, whatever the server claims
    if (!m_connection.isEncrypted())
    {
        fail(tr("%1 does not offer an encrypted connection.").arg(m_account.imapHost));

        return;
    }

    const QByteArray user = m_account.userName.toUtf8();
    const QByteArray password = m_account.password.toUtf8();
    QByteArrayList pieces;

    if (AccountStore::usesWebSignIn(m_account.imapHost))
    {
        if (!m_capabilities.contains("AUTH=XOAUTH2"))
        {
            fail(tr("%1 does not allow signing in with the browser.").arg(m_account.imapHost));

            return;
        }

        // The access token takes the place of the password
        pieces = { "AUTHENTICATE XOAUTH2", ("user=" + user + "\x01" "auth=Bearer " + password + "\x01\x01").toBase64() };
    }
    else if (m_capabilities.contains("AUTH=PLAIN"))
    {
        pieces = { "AUTHENTICATE PLAIN", (QByteArray(1, '\0') + user + QByteArray(1, '\0') + password).toBase64() };
    }
    else if (!m_capabilities.contains("LOGINDISABLED"))
    {
        pieces = { "LOGIN " };
        appendText(pieces, user);
        pieces.last() += ' ';
        appendText(pieces, password);
    }
    else
    {
        fail(tr("%1 does not allow signing in with a password.").arg(m_account.imapHost));

        return;
    }

    SecureMemory::wipe(m_account.password);
    queue(pieces, [this](bool ok, const QString &message)
    {
        if (!ok)
        {
            fail(tr("Signing in failed: %1").arg(message), true);

            return;
        }

        // Servers often offer more after signing in
        queue({ "CAPABILITY" }, [this](bool, const QString &)
        {
            readFolders();
        });
    });
}

void ImapClient::readFolders()
{
    listFolders([this](bool ok, const QString &message)
    {
        if (!ok)
        {
            fail(tr("The folders cannot be read: %1").arg(message));

            return;
        }

        m_ready = true;
        emit ready();

        for (qsizetype i = 0; i < qMin<qsizetype>(m_folders.size(), MAX_COUNTED_FOLDERS); ++i)
        {
            if (m_folders.at(i).selectable)
            {
                updateUnseen(m_folders.at(i).path);
            }
        }
    });
}

void ImapClient::listFolders(const DoneCallback &callback)
{
    auto folders_ptr = std::make_shared<QList<MailFolder>>();

    queue({ "LIST \"\" \"*\"" }, [this, folders_ptr, callback](bool ok, const QString &message)
    {
        if (!ok || folders_ptr->isEmpty())
        {
            callback(false, message);

            return;
        }

        // Special folders first, then the others by path
        std::sort(folders_ptr->begin(), folders_ptr->end(), [](const MailFolder &left, const MailFolder &right)
        {
            if (left.role != right.role)
            {
                return left.role < right.role;
            }

            return left.path.toLower() < right.path.toLower();
        });

        // Only the first folder keeps a purpose
        MailFolder::Role previous = MailFolder::Ordinary;

        for (MailFolder &folder : *folders_ptr)
        {
            if (folder.role != MailFolder::Ordinary && folder.role == previous)
            {
                folder.role = MailFolder::Ordinary;
            }
            else
            {
                previous = folder.role;
            }

            // The numbers known so far stay
            for (const MailFolder &known : std::as_const(m_folders))
            {
                if (known.path == folder.path)
                {
                    folder.unseen = known.unseen;
                }
            }
        }

        m_folders = *folders_ptr;
        callback(true, message);
    },
    [folders_ptr](const QList<ImapToken> &tokens)
    {
        if (tokens.size() < 4 || !tokens.constFirst().is("LIST"))
        {
            return;
        }

        MailFolder folder;
        folder.path = tokens.at(3).text;
        const QString path = ImapParser::decodeMailbox(folder.path);
        const QString delimiter = tokens.at(2).type == ImapToken::String ? QString::fromUtf8(tokens.at(2).text) : QString();
        folder.delimiter = delimiter.toUtf8();
        folder.nests = !delimiter.isEmpty();
        const QStringList parts = delimiter.isEmpty() ? QStringList { path } : path.split(delimiter);
        folder.name = parts.constLast();
        folder.depth = static_cast<int>(parts.size()) - 1;
        folder.role = folderRole(folder.path, folder.name, tokens.at(1).items);

        for (const ImapToken &flag : tokens.at(1).items)
        {
            folder.selectable = folder.selectable && !flag.is("\\Noselect") && !flag.is("\\NonExistent");
            folder.nests = folder.nests && !flag.is("\\Noinferiors");
        }

        // Control characters would break commands
        if (!folder.path.contains('\r') && !folder.path.contains('\n') && !folder.path.contains('\0'))
        {
            folders_ptr->append(folder);
        }
    });
}

QString ImapClient::nameProblem(const QByteArray &parent, const QString &name, const QByteArray &renamed) const
{
    // The wildcards of LIST cause trouble in other mail programs
    QString forbidden = QStringLiteral("*%");

    for (const MailFolder &folder : m_folders)
    {
        const QString delimiter = QString::fromUtf8(folder.delimiter);

        if (!forbidden.contains(delimiter))
        {
            forbidden.prepend(delimiter);
        }
    }

    const bool bad = std::any_of(name.begin(), name.end(), [&forbidden](QChar character)
    {
        return forbidden.contains(character) || character.category() == QChar::Other_Control;
    });

    if (name.trimmed().isEmpty() || name.size() > MAX_FOLDER_NAME || bad)
    {
        return tr("This name cannot be used. It must not contain %1").arg(forbidden.split(QString(), Qt::SkipEmptyParts).join(QLatin1Char(' ')));
    }

    for (const MailFolder &folder : m_folders)
    {
        const QString last = ImapParser::decodeMailbox(folder.path.mid(folder.parent().isEmpty() ? 0 : folder.parent().size() + folder.delimiter.size()));

        if (folder.path != renamed && folder.parent() == parent && last.compare(name, Qt::CaseInsensitive) == 0)
        {
            return tr("There is already a folder with this name.");
        }
    }

    return QString();
}

void ImapClient::createFolder(const QByteArray &parent, const QString &name, const DoneCallback &callback)
{
    const auto create = [this, name, callback](const QByteArray &prefix)
    {
        const QByteArray path = prefix + ImapParser::encodeMailbox(name);
        queueFor("CREATE", path, [this, path, callback](bool ok, const QString &message)
        {
            if (!ok)
            {
                callback(false, message);

                return;
            }

            // Many mail programs show subscribed folders only
            queueFor("SUBSCRIBE", path, nullptr);
            finishChange(callback);
        });
    };

    for (const MailFolder &folder : std::as_const(m_folders))
    {
        if (!parent.isEmpty() && folder.path == parent)
        {
            create(parent + folder.delimiter);

            return;
        }
    }

    if (!m_capabilities.contains("NAMESPACE"))
    {
        create(QByteArray());

        return;
    }

    // Some servers keep all folders of the user below the inbox: "* NAMESPACE (("INBOX." ".")) NIL NIL"
    auto prefix_ptr = std::make_shared<QByteArray>();
    queue({ "NAMESPACE" }, [create, prefix_ptr](bool, const QString &)
    {
        create(*prefix_ptr);
    },
    [prefix_ptr](const QList<ImapToken> &tokens)
    {
        if (tokens.size() > 1 && tokens.constFirst().is("NAMESPACE") && !tokens.at(1).items.isEmpty() && !tokens.at(1).items.constFirst().items.isEmpty())
        {
            const QByteArray prefix = tokens.at(1).items.constFirst().items.constFirst().text;

            // Control characters would break commands
            if (!prefix.contains('\r') && !prefix.contains('\n') && !prefix.contains('\0'))
            {
                *prefix_ptr = prefix;
            }
        }
    });
}

QByteArray ImapClient::renamedPath(const QByteArray &folder, const QString &name) const
{
    for (const MailFolder &item : m_folders)
    {
        if (item.path == folder && !item.parent().isEmpty())
        {
            return item.parent() + item.delimiter + ImapParser::encodeMailbox(name);
        }
    }

    return ImapParser::encodeMailbox(name);
}

void ImapClient::renameFolder(const QByteArray &folder, const QByteArray &target, const DoneCallback &callback)
{
    // Subfolders move along; subscriptions do not, because they belong to names
    QByteArrayList moved { folder };

    for (const MailFolder &item : std::as_const(m_folders))
    {
        if (item.isInside(folder))
        {
            moved.append(item.path);
        }
    }

    leave(folder);
    QByteArrayList pieces { "RENAME " };
    appendText(pieces, folder);
    pieces.last() += ' ';
    appendText(pieces, target);
    queue(pieces, [this, folder, target, moved, callback](bool ok, const QString &message)
    {
        if (!ok)
        {
            callback(false, message);

            return;
        }

        for (const QByteArray &path : moved)
        {
            queueFor("UNSUBSCRIBE", path, nullptr);
            queueFor("SUBSCRIBE", target + path.mid(folder.size()), nullptr);
        }

        finishChange(callback);
    });
}

void ImapClient::deleteFolder(const QByteArray &folder, const DoneCallback &callback)
{
    leave(folder);
    queueFor("DELETE", folder, [this, folder, callback](bool ok, const QString &message)
    {
        if (!ok)
        {
            callback(false, message);

            return;
        }

        queueFor("UNSUBSCRIBE", folder, nullptr);
        finishChange(callback);
    });
}

void ImapClient::finishChange(const DoneCallback &callback)
{
    QByteArrayList known;

    for (const MailFolder &folder : std::as_const(m_folders))
    {
        known.append(folder.path);
    }

    listFolders([this, known, callback](bool ok, const QString &message)
    {
        emit foldersChanged();
        callback(ok, message);

        for (const MailFolder &folder : QList<MailFolder>(m_folders))
        {
            if (folder.selectable && !known.contains(folder.path))
            {
                updateUnseen(folder.path);
            }
        }
    });
}

void ImapClient::queueFor(const QByteArray &command, const QByteArray &folder, const DoneCallback &done)
{
    QByteArrayList pieces { command + ' ' };
    appendText(pieces, folder);
    queue(pieces, done);
}

void ImapClient::leave(const QByteArray &folder)
{
    const bool inside = std::any_of(m_folders.cbegin(), m_folders.cend(), [this, &folder](const MailFolder &item)
    {
        return item.path == m_selected && item.isInside(folder);
    });

    if (m_selected == folder || inside)
    {
        select(folderFor(MailFolder::Inbox));
    }
}

void ImapClient::appendText(QByteArrayList &pieces, const QByteArray &text)
{
    const bool simple = std::all_of(text.begin(), text.end(), [](char character)
    {
        return character >= 0x20 && character < 0x7F;
    });

    if (simple)
    {
        pieces.last() += '"' + QByteArray(text).replace('\\', "\\\\").replace('"', "\\\"") + '"';
    }
    else
    {
        pieces.last() += '{' + QByteArray::number(text.size()) + '}';
        pieces.append(text);
    }
}

void ImapClient::fail(const QString &error, bool signInFailed)
{
    // Commands that fail because of this error must not announce another one
    if (m_failing)
    {
        return;
    }

    m_failing = true;
    const QQueue<Command> waiting = m_queue;
    close();

    for (const Command &command : waiting)
    {
        if (command.done)
        {
            command.done(false, error);
        }
    }

    // A callback may have tried to go on with the closed connection
    m_queue.clear();
    m_failing = false;
    emit failed(error, signInFailed);
}
