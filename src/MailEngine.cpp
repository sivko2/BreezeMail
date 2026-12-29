#include "MailEngine.h"

#include "HtmlSanitizer.h"
#include "SecureMemory.h"
#include "SmtpClient.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QMimeDatabase>
#include <QUrlQuery>

#include <utility>

// An access token is renewed this long before it expires, in seconds
static const int ACCESS_RESERVE_S = 120;
// Largest number of mails named in one command
static const int MAX_UIDS = 300;
// Number of mails shown at first and added by "more"
static const int PAGE_SIZE = 50;
// Largest number of search results
static const int MAX_RESULTS = 200;
// Largest file that can be attached, in bytes
static const qint64 MAX_ATTACHMENT = 50LL * 1024 * 1024;
// Largest number of recipients of one mail
static const int MAX_RECIPIENTS = 100;

MailEngine *MailEngine::s_instance_ptr = nullptr;

/*
 * Encodes the domain of an address for mail servers (international domain names).
 *
 * Parameters:
 * - email: Address.
 *
 * Returns: Address with an ASCII domain.
 */
static QString asciiDomain(const QString &email)
{
    if (!email.contains(QLatin1Char('@')))
    {
        return email;
    }

    const QString domain = email.section(QLatin1Char('@'), -1);
    const QByteArray ace = QUrl::toAce(domain);

    return ace.isEmpty() ? email : email.section(QLatin1Char('@'), 0, -2) + QLatin1Char('@') + QString::fromLatin1(ace);
}

/*
 * Reads the addresses of an address box.
 *
 * Parameters:
 * - text: Text of the box.
 * - invalid_ptr: Receives the first address that is not valid.
 *
 * Returns: Addresses.
 */
static QList<MailAddress> readAddresses(const QString &text, QString *invalid_ptr)
{
    QList<MailAddress> addresses = Mime::parseAddresses(text);

    for (MailAddress &address : addresses)
    {
        address.email = asciiDomain(address.email);

        if (!Mime::isValidAddress(address.email) && invalid_ptr->isEmpty())
        {
            *invalid_ptr = address.email;
        }
    }

    return addresses;
}

MailEngine::MailEngine(Settings *settings_ptr, ContactStore *contacts_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_contacts_ptr(contacts_ptr)
    , m_store(settings_ptr)
    , m_images_ptr(std::make_shared<ImageStore>())
    , m_limit(PAGE_SIZE)
    , m_total(0)
    , m_loading(false)
    , m_listSerial(0)
    , m_changes(0)
{
    s_instance_ptr = this;
    m_resolver.setEndpoint(m_settings_ptr->dohUrl());

    m_sidebarTimer.setSingleShot(true);
    m_sidebarTimer.setInterval(60);
    connect(&m_sidebarTimer, &QTimer::timeout, this, &MailEngine::sidebarChanged);

    // A new route applies at once: the connections are made anew (typing a port changes it often)
    m_routeTimer.setSingleShot(true);
    m_routeTimer.setInterval(800);
    connect(m_settings_ptr, &Settings::routeChanged, &m_routeTimer, qOverload<>(&QTimer::start));
    connect(&m_routeTimer, &QTimer::timeout, this, [this]()
    {
        m_resolver.setEndpoint(m_settings_ptr->dohUrl());
        const QStringList ids = m_sessions.keys();

        for (const QString &id : ids)
        {
            if (m_sessions[id].state != SignedOut)
            {
                // A renewal over the old route must not go on
                dropAccess(&m_sessions[id]);
                connectAccount(id);
            }
        }
    });

    connect(m_settings_ptr, &Settings::checkMinutesChanged, this, &MailEngine::updateTimer);
    connect(&m_checkTimer, &QTimer::timeout, this, &MailEngine::refresh);
    updateTimer();
    connect(m_settings_ptr, &Settings::languageChanged, this, [this]()
    {
        m_messages.retranslate();
        emit sidebarChanged();
    });

    for (const MailAccount &account : m_store.accounts())
    {
        addSession(account);
    }
}

MailEngine::~MailEngine()
{
    for (Session &session : m_sessions)
    {
        session.client_ptr->disconnect(this);
        session.client_ptr->close();
        session.waiting.clear();
        dropAccess(&session);
        SecureMemory::wipe(session.account.password);
    }

    s_instance_ptr = nullptr;
}

MailEngine *MailEngine::instance()
{
    return s_instance_ptr;
}

void MailEngine::start()
{
    for (const MailAccount &account : m_store.accounts())
    {
        connectAccount(account.id);
    }
}

void MailEngine::burn()
{
    for (Session &session : m_sessions)
    {
        session.client_ptr->close();
        dropAccess(&session);
        session.state = SignedOut;
        session.error.clear();
        SecureMemory::wipe(session.account.password);
    }

    ++m_listSerial;
    m_messages.setHeaders(QList<MailHeader>(), false);
    m_account.clear();
    m_folder.clear();
    m_search.clear();
    m_total = 0;
    m_loading = false;
    m_listError.clear();
    m_attachments.clear();
    m_opener.clean();
    m_resolver.clearCache();
    emit forgetRequested(QString());
    emit folderChanged();
    emit listStateChanged();
    touchSidebar();
}

QVariantMap MailEngine::accountDetails(const QString &id) const
{
    const MailAccount account = m_store.find(id);

    return account.id.isEmpty() ? QVariantMap() : account.toMap();
}

QVariantList MailEngine::mailProviders() const
{
    return AccountStore::providers();
}

QVariantMap MailEngine::suggestServers(const QString &email, const QString &providerId) const
{
    return AccountStore::suggest(email, providerId);
}

QString MailEngine::saveAccount(const QVariantMap &values)
{
    MailAccount account = m_store.find(values.value(QStringLiteral("id")).toString());
    const bool isNew = account.id.isEmpty();

    if (isNew)
    {
        account.id = SecureMemory::randomToken(8);
    }

    const QString oldUser = account.userName;
    const QString oldHost = account.imapHost;
    const QString typed = values.value(QStringLiteral("password")).toString();
    const QString known = m_sessions.value(account.id).account.password;
    account.name = values.value(QStringLiteral("name")).toString().simplified();
    account.email = values.value(QStringLiteral("email")).toString().trimmed();
    account.userName = values.value(QStringLiteral("userName")).toString().trimmed();
    account.password = typed.isEmpty() ? (known.isEmpty() ? account.password : known) : typed;
    account.savePassword = values.value(QStringLiteral("savePassword")).toBool();
    account.signature = values.value(QStringLiteral("signature")).toString();
    account.imapHost = values.value(QStringLiteral("imapHost")).toString().trimmed();
    account.imapPort = values.value(QStringLiteral("imapPort")).toInt();
    account.imapSecurity = values.value(QStringLiteral("imapSecurity")).toInt();
    account.smtpHost = values.value(QStringLiteral("smtpHost")).toString().trimmed();
    account.smtpPort = values.value(QStringLiteral("smtpPort")).toInt();
    account.smtpSecurity = values.value(QStringLiteral("smtpSecurity")).toInt();

    if (!Mime::isValidAddress(account.email))
    {
        return tr("Enter a valid mail address.");
    }

    if (account.imapHost.isEmpty() || account.smtpHost.isEmpty())
    {
        return tr("Enter the servers for reading and sending.");
    }

    if (account.imapPort < 1 || account.imapPort > 65535 || account.smtpPort < 1 || account.smtpPort > 65535)
    {
        return tr("A port is a number from 1 to 65535.");
    }

    const QString obstacle = AccountStore::obstacle(account.imapHost);

    if (!obstacle.isEmpty())
    {
        return obstacle;
    }

    account.password = AccountStore::cleanPassword(account.imapHost, account.password);

    if (account.userName.isEmpty())
    {
        account.userName = account.email;
    }

    // The token of a browser sign-in belongs to one user and one server
    const bool onWeb = AccountStore::usesWebSignIn(account.imapHost);
    const bool otherUser = account.userName != oldUser || account.imapHost != oldHost;

    if (onWeb || AccountStore::usesWebSignIn(oldHost))
    {
        account.password = otherUser ? (onWeb ? QString() : typed) : account.password;
    }

    if (!m_store.save(account))
    {
        return tr("The account could not be stored.");
    }

    if (isNew)
    {
        addSession(account);
    }

    if (otherUser)
    {
        dropAccess(&m_sessions[account.id]);
    }

    m_sessions[account.id].account = account;
    emit accountsChanged();

    if (isNew && onWeb)
    {
        signInOnWeb(account.id, account.savePassword);
    }
    else
    {
        connectAccount(account.id);
    }

    return QString();
}

void MailEngine::removeAccount(const QString &id)
{
    if (!m_sessions.contains(id))
    {
        return;
    }

    Session session = m_sessions.take(id);
    session.client_ptr->disconnect(this);
    session.client_ptr->close();
    session.client_ptr->deleteLater();
    dropAccess(&session);
    SecureMemory::wipe(session.account.password);
    m_store.remove(id);
    emit forgetRequested(id);

    if (m_account == id)
    {
        ++m_listSerial;
        m_messages.setHeaders(QList<MailHeader>(), false);
        m_account.clear();
        m_folder.clear();
        m_search.clear();
        m_total = 0;
        m_loading = false;
        m_listError.clear();
        emit folderChanged();
        emit listStateChanged();
    }

    emit accountsChanged();
    touchSidebar();
}

void MailEngine::connectAccount(const QString &id)
{
    if (!m_sessions.contains(id))
    {
        return;
    }

    Session &session = m_sessions[id];

    if (session.account.password.isEmpty())
    {
        session.account.password = m_store.find(id).password;
    }

    if (session.account.password.isEmpty() && !hasAccess(session))
    {
        session.client_ptr->close();
        session.state = SignedOut;
        touchSidebar();
        emit passwordRequested(id, session.account.email, QString());

        return;
    }

    session.state = Connecting;
    session.error.clear();
    touchSidebar();
    withAccess(id, [this, id](const MailAccount &account, const QString &error)
    {
        if (!m_sessions.contains(id))
        {
            return;
        }

        Session &ready = m_sessions[id];

        if (error.isEmpty())
        {
            ready.client_ptr->open(account);

            return;
        }

        // Without a token left the user has to sign in again, otherwise it is tried again later
        const bool ask = ready.account.password.isEmpty();
        ready.client_ptr->close();
        ready.state = ask ? SignedOut : Failed;
        ready.error = error;
        touchSidebar();

        if (ask)
        {
            emit passwordRequested(id, ready.account.email, error);
        }
    });
}

bool MailEngine::usesWebSignIn(const QString &id) const
{
    return AccountStore::usesWebSignIn(m_sessions.value(id).account.imapHost);
}

void MailEngine::signInOnWeb(const QString &id, bool save)
{
    if (!m_sessions.contains(id) || !usesWebSignIn(id))
    {
        return;
    }

    Session &session = m_sessions[id];
    dropAccess(&session);
    session.client_ptr->close();
    session.state = SignedOut;
    session.error.clear();
    session.account.savePassword = save;
    touchSidebar();

    MicrosoftSignIn *signIn_ptr = new MicrosoftSignIn(m_settings_ptr, &m_resolver, this);
    session.signIn_ptr = signIn_ptr;
    connect(signIn_ptr, &MicrosoftSignIn::finished, this, [this, id](const SignInResult &result)
    {
        finishSignIn(id, result, true);
    });
    emit notice(tr("Go on in your browser to sign in."));
    signIn_ptr->openBrowser(session.account.email);
}

bool MailEngine::hasAccess(const Session &session)
{
    return !session.accessToken.isEmpty() && QDateTime::currentDateTimeUtc().addSecs(ACCESS_RESERVE_S) < session.accessExpires;
}

void MailEngine::withAccess(const QString &id, const AccessCallback &callback)
{
    Session &session = m_sessions[id];
    MailAccount account = session.account;

    if (!AccountStore::usesWebSignIn(account.imapHost))
    {
        callback(account, QString());

        return;
    }

    if (hasAccess(session))
    {
        account.password = session.accessToken;
        callback(account, QString());

        return;
    }

    session.waiting.append(callback);

    if (!session.signIn_ptr.isNull())
    {
        return;
    }

    MicrosoftSignIn *signIn_ptr = new MicrosoftSignIn(m_settings_ptr, &m_resolver, this);
    session.signIn_ptr = signIn_ptr;
    connect(signIn_ptr, &MicrosoftSignIn::finished, this, [this, id](const SignInResult &result)
    {
        finishSignIn(id, result, false);
    });
    signIn_ptr->refresh(session.account.password);
}

void MailEngine::finishSignIn(const QString &id, const SignInResult &result, bool byUser)
{
    if (!m_sessions.contains(id))
    {
        return;
    }

    Session &session = m_sessions[id];

    if (!session.signIn_ptr.isNull())
    {
        session.signIn_ptr->deleteLater();
        session.signIn_ptr = nullptr;
    }

    if (result.error.isEmpty())
    {
        session.accessToken = result.accessToken;
        session.accessExpires = QDateTime::currentDateTimeUtc().addSecs(result.seconds);

        // Every renewal can bring a new refresh token, which replaces the old one
        if (!result.refreshToken.isEmpty())
        {
            session.account.password = result.refreshToken;
        }

        m_store.save(session.account);
    }
    else if (result.refused)
    {
        SecureMemory::wipe(session.account.password);
        m_store.save(session.account);
    }

    MailAccount account = session.account;
    account.password = session.accessToken;
    const QList<AccessCallback> waiting = std::exchange(session.waiting, {});

    for (const AccessCallback &callback : waiting)
    {
        callback(account, result.error);
    }

    if (!byUser || !m_sessions.contains(id))
    {
        return;
    }

    if (result.error.isEmpty())
    {
        connectAccount(id);
    }
    else
    {
        emit passwordRequested(id, account.email, result.error);
    }
}

void MailEngine::dropAccess(Session *session_ptr)
{
    SecureMemory::wipe(session_ptr->accessToken);

    if (!session_ptr->signIn_ptr.isNull())
    {
        session_ptr->signIn_ptr->disconnect(this);
        session_ptr->signIn_ptr->deleteLater();
        session_ptr->signIn_ptr = nullptr;
    }

    const MailAccount account = session_ptr->account;
    const QList<AccessCallback> waiting = std::exchange(session_ptr->waiting, {});

    for (const AccessCallback &callback : waiting)
    {
        callback(account, tr("The sign-in was interrupted."));
    }
}

void MailEngine::providePassword(const QString &id, const QString &password, bool save)
{
    if (!m_sessions.contains(id) || password.isEmpty())
    {
        return;
    }

    Session &session = m_sessions[id];
    session.account.password = AccountStore::cleanPassword(session.account.imapHost, password);
    session.account.savePassword = save;
    m_store.save(session.account);
    connectAccount(id);
}

QVariantMap MailEngine::securityInfo(const QString &id) const
{
    const auto it = m_sessions.constFind(id);

    return it == m_sessions.constEnd() ? QVariantMap() : it->client_ptr->securityInfo();
}

void MailEngine::selectFolder(const QString &account, const QString &folder)
{
    if (!m_sessions.contains(account))
    {
        return;
    }

    const bool same = account == m_account && folder.toUtf8() == m_folder && m_search.isEmpty();

    if (!same)
    {
        m_messages.setHeaders(QList<MailHeader>(), false);
        m_total = 0;
        m_limit = PAGE_SIZE;
    }

    m_account = account;
    m_folder = folder.toUtf8();
    m_search.clear();
    emit folderChanged();
    readList();
}

void MailEngine::refresh()
{
    const QStringList ids = m_sessions.keys();

    for (const QString &id : ids)
    {
        const Session &session = m_sessions[id];

        if (session.state == Failed)
        {
            connectAccount(id);
        }
        else if (session.state == Online)
        {
            session.client_ptr->checkInbox();
        }
    }

    if (client(m_account) != nullptr)
    {
        readList();
    }
}

void MailEngine::loadMore()
{
    if (!m_loading && m_search.isEmpty() && m_messages.count() < m_total)
    {
        m_limit += PAGE_SIZE;
        readList();
    }
}

void MailEngine::search(const QString &text)
{
    if (m_folder.isEmpty() || text.trimmed() == m_search)
    {
        return;
    }

    m_search = text.trimmed();
    m_messages.setHeaders(QList<MailHeader>(), false);
    m_total = 0;
    emit folderChanged();
    readList();
}

void MailEngine::setSeen(const QString &account, const QString &folder, quint32 uid, bool on)
{
    setManySeen(account, folder, { uid }, on);
}

void MailEngine::setManySeen(const QString &account, const QString &folder, const QList<quint32> &uids, bool on)
{
    ImapClient *client_ptr = client(account);

    if (client_ptr == nullptr)
    {
        return;
    }

    ++m_changes;
    const bool listed = account == m_account && folder.toUtf8() == m_folder;
    QList<quint32> changed;

    for (quint32 uid : uids)
    {
        bool was = !on;

        if (listed)
        {
            m_messages.update(uid, [on, &was](MailHeader &header)
            {
                was = header.seen;
                header.seen = on;
            });
        }

        if (was != on)
        {
            changed.append(uid);
        }
    }

    if (changed.isEmpty())
    {
        return;
    }

    const int count = static_cast<int>(changed.size());
    client_ptr->adjustUnseen(folder.toUtf8(), on ? -count : count);

    // Servers limit the length of a command
    for (qsizetype first = 0; first < changed.size(); first += MAX_UIDS)
    {
        client_ptr->setFlag(folder.toUtf8(), changed.mid(first, MAX_UIDS), "\\Seen", on, reportFailure());
    }
}

void MailEngine::setFlagged(const QString &account, const QString &folder, quint32 uid, bool on)
{
    setManyFlagged(account, folder, { uid }, on);
}

void MailEngine::setManyFlagged(const QString &account, const QString &folder, const QList<quint32> &uids, bool on)
{
    ImapClient *client_ptr = client(account);
    QList<quint32> changed;

    for (quint32 uid : uids)
    {
        if (isFlagged(account, folder, uid, !on) != on)
        {
            changed.append(uid);
        }
    }

    if (client_ptr == nullptr || changed.isEmpty())
    {
        return;
    }

    showFlagged(account, folder, changed, on);

    // Servers limit the length of a command
    for (qsizetype first = 0; first < changed.size(); first += MAX_UIDS)
    {
        const QList<quint32> part = changed.mid(first, MAX_UIDS);
        client_ptr->setFlag(folder.toUtf8(), part, "\\Flagged", on, [this, account, folder, part, on](bool ok, const QString &message)
        {
            if (!ok)
            {
                // The server did not take it: show what it still has
                showFlagged(account, folder, part, !on);
                emit notice(message);
            }
        });
    }
}

bool MailEngine::isFlagged(const QString &account, const QString &folder, quint32 uid, bool fallback) const
{
    const int row = account == m_account && folder.toUtf8() == m_folder ? m_messages.indexOf(uid) : -1;

    return row < 0 ? fallback : m_messages.data(m_messages.index(row), MessageListModel::FlaggedRole).toBool();
}

void MailEngine::showFlagged(const QString &account, const QString &folder, const QList<quint32> &uids, bool on)
{
    const bool listed = account == m_account && folder.toUtf8() == m_folder;
    ++m_changes;

    for (quint32 uid : uids)
    {
        if (listed)
        {
            m_messages.update(uid, [on](MailHeader &header)
            {
                header.flagged = on;
            });
        }

        emit flaggedChanged(account, folder, uid, on);
    }
}

bool MailEngine::deletesForGood(const QString &account, const QString &folder) const
{
    const QString trash = folderFor(account, MailFolder::Trash);

    return trash.isEmpty() || trash == folder;
}

void MailEngine::removeMessage(const QString &account, const QString &folder, quint32 uid)
{
    removeMessages(account, folder, { uid });
}

void MailEngine::removeMessages(const QString &account, const QString &folder, const QList<quint32> &uids)
{
    const bool forGood = deletesForGood(account, folder);
    takeAway(account, folder, uids, forGood ? QString() : folderFor(account, MailFolder::Trash));
}

void MailEngine::moveMessage(const QString &account, const QString &folder, quint32 uid, const QString &target)
{
    moveMessages(account, folder, { uid }, target);
}

void MailEngine::moveMessages(const QString &account, const QString &folder, const QList<quint32> &uids, const QString &target)
{
    if (!target.isEmpty() && target != folder)
    {
        takeAway(account, folder, uids, target);
    }
}

bool MailEngine::isOwnFolder(const QString &account, const QString &folder, QStringList *inside_ptr) const
{
    const ImapClient *client_ptr = client(account);
    const QByteArray path = folder.toUtf8();
    bool own = false;

    if (client_ptr == nullptr)
    {
        return false;
    }

    for (const MailFolder &item : client_ptr->folders())
    {
        own = own || (item.path == path && item.role == MailFolder::Ordinary);

        if (item.isInside(path))
        {
            inside_ptr->append(QString::fromUtf8(item.path));
        }
    }

    return own;
}

QString MailEngine::createFolder(const QString &account, const QString &parent, const QString &name)
{
    ImapClient *client_ptr = client(account);

    if (client_ptr == nullptr)
    {
        return tr("The account is not connected.");
    }

    const QString problem = client_ptr->nameProblem(parent.toUtf8(), name.trimmed());

    if (problem.isEmpty())
    {
        client_ptr->createFolder(parent.toUtf8(), name.trimmed(), reportFailure());
    }

    return problem;
}

QString MailEngine::renameFolder(const QString &account, const QString &folder, const QString &name)
{
    ImapClient *client_ptr = client(account);
    QStringList gone { folder };

    if (client_ptr == nullptr || !isOwnFolder(account, folder, &gone))
    {
        return tr("The account is not connected.");
    }

    const QByteArray path = folder.toUtf8();
    const QByteArray target = client_ptr->renamedPath(path, name.trimmed());

    if (target == path)
    {
        return QString();
    }

    QByteArray parent;

    for (const MailFolder &item : client_ptr->folders())
    {
        parent = item.path == path ? item.parent() : parent;
    }

    const QString problem = client_ptr->nameProblem(parent, name.trimmed(), path);

    if (!problem.isEmpty())
    {
        return problem;
    }

    client_ptr->renameFolder(path, target, [this, account, path, target, gone](bool ok, const QString &message)
    {
        if (!ok)
        {
            emit notice(message);

            return;
        }

        // The numbers of the mails may be new too, so nothing of the old folder stays open
        for (const QString &old : gone)
        {
            emit folderGone(account, old);
        }

        if (account == m_account && gone.contains(QString::fromUtf8(m_folder)))
        {
            selectFolder(account, QString::fromUtf8(target + m_folder.mid(path.size())));
        }
    });

    return QString();
}

void MailEngine::deleteFolder(const QString &account, const QString &folder)
{
    ImapClient *client_ptr = client(account);
    QStringList inside;

    if (client_ptr == nullptr || !isOwnFolder(account, folder, &inside))
    {
        return;
    }

    if (!inside.isEmpty())
    {
        emit notice(tr("This folder contains other folders. Delete them first."));

        return;
    }

    client_ptr->deleteFolder(folder.toUtf8(), [this, account, folder](bool ok, const QString &message)
    {
        if (!ok)
        {
            emit notice(message);

            return;
        }

        emit folderGone(account, folder);

        if (account == m_account && folder.toUtf8() == m_folder)
        {
            selectFolder(account, folderFor(account, MailFolder::Inbox));
        }
    });
}

void MailEngine::takeAway(const QString &account, const QString &folder, const QList<quint32> &uids, const QString &target)
{
    ImapClient *client_ptr = client(account);

    if (client_ptr == nullptr || uids.isEmpty())
    {
        return;
    }

    const bool many = uids.size() > 1;
    const auto done = [this, account, folder, target, many](bool ok, const QString &message)
    {
        ImapClient *now_ptr = client(account);

        if (!ok)
        {
            emit notice(message);
        }

        if (now_ptr == nullptr)
        {
            return;
        }

        now_ptr->updateUnseen(folder.toUtf8());

        if (!target.isEmpty())
        {
            now_ptr->updateUnseen(target.toUtf8());
        }

        // Mails that could not be taken away come back into the list; after many, older ones fill it up
        if ((!ok || (many && m_messages.count() < m_total)) && account == m_account && folder.toUtf8() == m_folder)
        {
            readList();
        }
    };

    // Servers limit the length of a command
    for (qsizetype first = 0; first < uids.size(); first += MAX_UIDS)
    {
        const QList<quint32> part = uids.mid(first, MAX_UIDS);

        if (target.isEmpty())
        {
            client_ptr->remove(folder.toUtf8(), part, done);
        }
        else
        {
            client_ptr->move(folder.toUtf8(), part, target.toUtf8(), done);
        }
    }

    if (account == m_account && folder.toUtf8() == m_folder)
    {
        ++m_changes;

        for (quint32 uid : uids)
        {
            m_messages.remove(uid);
        }

        m_total = qMax(0, m_total - static_cast<int>(uids.size()));
        emit listStateChanged();
    }

    for (quint32 uid : uids)
    {
        emit messageGone(account, folder, uid);
    }
}

QString MailEngine::folderFor(const QString &account, int role) const
{
    const ImapClient *client_ptr = client(account);

    return client_ptr == nullptr ? QString() : QString::fromUtf8(client_ptr->folderFor(static_cast<MailFolder::Role>(role)));
}

QVariantList MailEngine::foldersOf(const QString &account) const
{
    const ImapClient *client_ptr = client(account);
    QVariantList result;

    if (client_ptr == nullptr)
    {
        return result;
    }

    for (const MailFolder &folder : client_ptr->folders())
    {
        if (folder.selectable)
        {
            result.append(QVariantMap { { QStringLiteral("path"), QString::fromUtf8(folder.path) },
                                        { QStringLiteral("name"), folder.role == MailFolder::Inbox ? tr("Inbox") : folder.name },
                                        { QStringLiteral("depth"), folder.role == MailFolder::Ordinary ? folder.depth : 0 } });
        }
    }

    return result;
}

QVariantMap MailEngine::attachFile(const QUrl &file)
{
    QFile source(file.toLocalFile());
    const QString name = QFileInfo(source).fileName();

    if (!file.isLocalFile() || !source.open(QIODevice::ReadOnly))
    {
        return { { QStringLiteral("error"), tr("%1 cannot be read.").arg(name) } };
    }

    if (source.size() > MAX_ATTACHMENT)
    {
        return { { QStringLiteral("error"), tr("%1 is larger than 50 MB.").arg(name) } };
    }

    MailAttachment attachment;
    attachment.name = name;
    attachment.data = source.readAll();
    // Decided by the name only, like other programs do
    attachment.mimeType = QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension).name();

    return keepAttachment(attachment);
}

QVariantMap MailEngine::attachData(const QString &name, const QString &mimeType, const QByteArray &data)
{
    if (data.isEmpty())
    {
        return { { QStringLiteral("error"), tr("%1 is empty.").arg(name) } };
    }

    if (data.size() > MAX_ATTACHMENT)
    {
        return { { QStringLiteral("error"), tr("%1 is larger than 50 MB.").arg(name) } };
    }

    MailAttachment attachment;
    attachment.name = name;
    attachment.mimeType = mimeType;
    attachment.data = data;

    return keepAttachment(attachment);
}

QVariantMap MailEngine::keepAttachment(const MailAttachment &attachment)
{
    const QString token = SecureMemory::randomToken(8);
    m_attachments.insert(token, attachment);

    return { { QStringLiteral("token"), token }, { QStringLiteral("name"), attachment.name },
             { QStringLiteral("size"), QLocale().formattedDataSize(attachment.data.size(), 1, QLocale::DataSizeTraditionalFormat) } };
}

AttachmentOpener *MailEngine::opener()
{
    return &m_opener;
}

void MailEngine::releaseAttachments(const QStringList &tokens)
{
    for (const QString &token : tokens)
    {
        m_attachments.remove(token);
    }
}

QString MailEngine::send(const QString &token, const QVariantMap &values)
{
    const QString id = values.value(QStringLiteral("account")).toString();

    if (!m_sessions.contains(id))
    {
        return tr("Choose the account to send from.");
    }

    const MailAccount account = m_sessions[id].account;

    if (account.password.isEmpty() && !hasAccess(m_sessions[id]))
    {
        connectAccount(id);

        return tr("Sign in to %1 first, then send again.").arg(account.email);
    }

    QString invalid;
    OutgoingMail mail;
    mail.from = { account.name, asciiDomain(account.email) };
    mail.to = readAddresses(values.value(QStringLiteral("to")).toString(), &invalid);
    mail.cc = readAddresses(values.value(QStringLiteral("cc")).toString(), &invalid);
    // Hidden recipients are named to the server only, never in the mail
    const QList<MailAddress> bcc = readAddresses(values.value(QStringLiteral("bcc")).toString(), &invalid);
    mail.subject = values.value(QStringLiteral("subject")).toString();
    mail.text = values.value(QStringLiteral("body")).toString();
    mail.inReplyTo = values.value(QStringLiteral("inReplyTo")).toString();
    mail.references = values.value(QStringLiteral("references")).toString();

    if (!invalid.isEmpty())
    {
        return tr("\"%1\" is not a valid mail address.").arg(invalid);
    }

    QStringList recipients;

    for (const MailAddress &address : mail.to + mail.cc + bcc)
    {
        if (!recipients.contains(address.email, Qt::CaseInsensitive))
        {
            recipients.append(address.email);
        }
    }

    if (recipients.isEmpty())
    {
        return tr("Enter at least one recipient.");
    }

    if (recipients.size() > MAX_RECIPIENTS)
    {
        return tr("A mail can have at most %1 recipients.").arg(MAX_RECIPIENTS);
    }

    const QStringList tokens = values.value(QStringLiteral("attachments")).toStringList();

    for (const QString &attachment : tokens)
    {
        // Never send a mail that silently misses something
        if (!m_attachments.contains(attachment))
        {
            return tr("An attachment is not available any more. Attach it again.");
        }

        mail.attachments.append(m_attachments.value(attachment));
    }

    const QByteArray raw = Mime::build(mail);
    const QString originalFolder = values.value(QStringLiteral("originalFolder")).toString();
    const quint32 originalUid = values.value(QStringLiteral("originalUid")).toUInt();
    SmtpClient *smtp_ptr = new SmtpClient(m_settings_ptr, &m_resolver, this);

    connect(smtp_ptr, &SmtpClient::finished, this, [this, token, id, raw, originalFolder, originalUid](bool ok, const QString &error)
    {
        ImapClient *client_ptr = client(id);

        if (ok && client_ptr != nullptr)
        {
            const QByteArray sent = client_ptr->folderFor(MailFolder::Sent);
            // Gmail keeps a copy of every mail by itself
            const bool automatic = m_sessions[id].account.smtpHost.endsWith(QLatin1String("gmail.com"), Qt::CaseInsensitive);

            if (!sent.isEmpty() && !automatic)
            {
                client_ptr->append(sent, raw, [this](bool stored, const QString &message)
                {
                    if (!stored)
                    {
                        emit notice(tr("The mail was sent, but no copy could be stored: %1").arg(message));
                    }
                });
            }

            if (originalUid != 0)
            {
                ++m_changes;
                client_ptr->setFlag(originalFolder.toUtf8(), { originalUid }, "\\Answered", true, nullptr);

                if (id == m_account && originalFolder.toUtf8() == m_folder)
                {
                    m_messages.update(originalUid, [](MailHeader &header)
                    {
                        header.answered = true;
                    });
                }
            }
        }

        emit sendFinished(token, ok, error);
    });
    // A route change or a new sign-in may end the waiting while the object is already gone
    withAccess(id, [this, token, recipients, raw, smtp = QPointer<SmtpClient>(smtp_ptr)](const MailAccount &ready, const QString &error)
    {
        if (smtp.isNull())
        {
            return;
        }

        if (!error.isEmpty())
        {
            smtp->deleteLater();
            emit sendFinished(token, false, error);

            return;
        }

        smtp->send(ready, recipients, raw);
    });

    return QString();
}

QVariantMap MailEngine::checkLink(const QString &link) const
{
    const QString clean = HtmlSanitizer::cleanLink(link);

    if (clean.isEmpty())
    {
        return QVariantMap();
    }

    // International names are shown encoded, so look-alike letters are visible
    const QString host = QString::fromLatin1(QUrl::toAce(QUrl(clean).host()));

    return { { QStringLiteral("url"), clean }, { QStringLiteral("host"), host },
             { QStringLiteral("mailto"), clean.startsWith(QLatin1String("mailto:")) } };
}

void MailEngine::openLink(const QString &link) const
{
    const QUrl url(HtmlSanitizer::cleanLink(link));

    if (url.scheme() == QLatin1String("https"))
    {
        QDesktopServices::openUrl(url);
    }
}

QVariantMap MailEngine::parseMailto(const QString &link) const
{
    const QUrl url(link.trimmed());
    QVariantMap result;

    if (url.scheme() != QLatin1String("mailto"))
    {
        return result;
    }

    const QUrlQuery query(url);
    QStringList to;

    if (!url.path().isEmpty())
    {
        to.append(url.path(QUrl::FullyDecoded));
    }

    const QList<QPair<QString, QString>> items = query.queryItems(QUrl::FullyDecoded);

    for (const QPair<QString, QString> &item : items)
    {
        const QString name = item.first.toLower();

        if (name == QLatin1String("to"))
        {
            to.append(item.second);
        }
        else if (name == QLatin1String("cc") || name == QLatin1String("subject") || name == QLatin1String("body"))
        {
            // Only these are taken over: a link must not add hidden recipients or files
            result[name] = item.second;
        }
    }

    result[QStringLiteral("to")] = to.join(QStringLiteral(", "));

    return result;
}

void MailEngine::copyText(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}

QVariantList MailEngine::sidebar() const
{
    QVariantList rows;

    for (const MailAccount &account : m_store.accounts())
    {
        const Session session = m_sessions.value(account.id);
        rows.append(QVariantMap { { QStringLiteral("kind"), QStringLiteral("account") }, { QStringLiteral("account"), account.id },
                                  { QStringLiteral("name"), account.email }, { QStringLiteral("state"), static_cast<int>(session.state) },
                                  { QStringLiteral("error"), session.error } });

        if (session.state != Online)
        {
            continue;
        }

        for (const MailFolder &folder : session.client_ptr->folders())
        {
            rows.append(QVariantMap { { QStringLiteral("kind"), QStringLiteral("folder") }, { QStringLiteral("account"), account.id },
                                      { QStringLiteral("folder"), QString::fromUtf8(folder.path) },
                                      { QStringLiteral("name"), folder.role == MailFolder::Inbox ? tr("Inbox") : folder.name },
                                      { QStringLiteral("role"), static_cast<int>(folder.role) }, { QStringLiteral("depth"), folder.role == MailFolder::Ordinary ? folder.depth : 0 },
                                      { QStringLiteral("selectable"), folder.selectable }, { QStringLiteral("nests"), folder.nests },
                                      { QStringLiteral("unseen"), folder.unseen } });
        }
    }

    return rows;
}

int MailEngine::unread() const
{
    int result = 0;

    for (const Session &session : m_sessions)
    {
        if (session.state != Online)
        {
            continue;
        }

        for (const MailFolder &folder : session.client_ptr->folders())
        {
            result += folder.role == MailFolder::Inbox ? qMax(0, folder.unseen) : 0;
        }
    }

    return result;
}

QVariantList MailEngine::accounts() const
{
    QVariantList result;

    for (const MailAccount &account : m_store.accounts())
    {
        result.append(QVariantMap { { QStringLiteral("id"), account.id }, { QStringLiteral("email"), account.email },
                                    { QStringLiteral("name"), account.name }, { QStringLiteral("signature"), account.signature } });
    }

    return result;
}

MessageListModel *MailEngine::messages()
{
    return &m_messages;
}

QString MailEngine::currentAccount() const
{
    return m_account;
}

QString MailEngine::currentFolder() const
{
    return QString::fromUtf8(m_folder);
}

QString MailEngine::currentName() const
{
    const ImapClient *client_ptr = client(m_account);

    if (client_ptr != nullptr)
    {
        for (const MailFolder &folder : client_ptr->folders())
        {
            if (folder.path == m_folder)
            {
                return folder.role == MailFolder::Inbox ? tr("Inbox") : folder.name;
            }
        }
    }

    return QString();
}

int MailEngine::currentRole() const
{
    const ImapClient *client_ptr = client(m_account);

    if (client_ptr != nullptr)
    {
        for (const MailFolder &folder : client_ptr->folders())
        {
            if (folder.path == m_folder)
            {
                return folder.role;
            }
        }
    }

    return MailFolder::Ordinary;
}

QString MailEngine::searchText() const
{
    return m_search;
}

bool MailEngine::loading() const
{
    return m_loading;
}

int MailEngine::total() const
{
    return m_total;
}

QString MailEngine::listError() const
{
    return m_listError;
}

bool MailEngine::online() const
{
    for (const Session &session : m_sessions)
    {
        if (session.state == Online)
        {
            return true;
        }
    }

    return false;
}

void MailEngine::fetchMessage(const QString &account, const QString &folder, quint32 uid,
                              const std::function<void(bool, const QString &, const QByteArray &)> &callback, qint64 limit)
{
    ImapClient *client_ptr = client(account);

    if (client_ptr == nullptr)
    {
        callback(false, tr("The account is not connected."), QByteArray());

        return;
    }

    client_ptr->fetchMessage(folder.toUtf8(), uid, callback, limit);
}

ImageLoader *MailEngine::createImageLoader(QObject *parent_ptr)
{
    return new ImageLoader(m_settings_ptr, &m_resolver, &m_filter, parent_ptr);
}

QString MailEngine::accountEmail(const QString &id) const
{
    return m_store.find(id).email;
}

Settings *MailEngine::settings() const
{
    return m_settings_ptr;
}

DohResolver *MailEngine::resolver()
{
    return &m_resolver;
}

ContactStore *MailEngine::contacts() const
{
    return m_contacts_ptr;
}

std::shared_ptr<ImageStore> MailEngine::images() const
{
    return m_images_ptr;
}

const RequestFilter &MailEngine::filter() const
{
    return m_filter;
}

void MailEngine::addSession(const MailAccount &account)
{
    const QString id = account.id;
    Session session;
    session.account = account;
    session.client_ptr = new ImapClient(m_settings_ptr, &m_resolver, this);
    m_sessions.insert(id, session);
    ImapClient *client_ptr = session.client_ptr;

    connect(client_ptr, &ImapClient::foldersChanged, this, &MailEngine::touchSidebar);
    connect(client_ptr, &ImapClient::newMail, this, [this, id]()
    {
        emit newMail(id, m_sessions[id].account.email);
    });
    connect(client_ptr, &ImapClient::folderGrew, this, [this, id](const QByteArray &folder)
    {
        if (m_account == id && m_folder == folder && m_search.isEmpty())
        {
            readList();
        }
    });
    connect(client_ptr, &ImapClient::ready, this, [this, id, client_ptr]()
    {
        m_sessions[id].state = Online;
        touchSidebar();

        // The first account that is ready shows its inbox; after a reconnection the list is read again
        if (m_account.isEmpty())
        {
            selectFolder(id, QString::fromUtf8(client_ptr->folderFor(MailFolder::Inbox)));
        }
        else if (m_account == id)
        {
            emit folderChanged();
            readList();
        }
    });
    connect(client_ptr, &ImapClient::failed, this, [this, id](const QString &error, bool signInFailed)
    {
        Session &failed = m_sessions[id];
        failed.state = signInFailed ? SignedOut : Failed;
        failed.error = error;
        touchSidebar();

        // A refused password is forgotten; it is not tried again by itself
        if (signInFailed)
        {
            const bool onWeb = AccountStore::usesWebSignIn(failed.account.imapHost);
            // After a browser sign-in only the access token was refused, usually because IMAP is turned off
            SecureMemory::wipe(onWeb ? failed.accessToken : failed.account.password);
            emit passwordRequested(id, failed.account.email, onWeb
                ? tr("%1\nCheck that IMAP is turned on in Outlook.com > Settings > Mail > Forwarding and IMAP, and that you signed in as %2.")
                    .arg(error, failed.account.email) : error);
        }
    });
}

ImapClient *MailEngine::client(const QString &account) const
{
    const auto it = m_sessions.constFind(account);

    return it != m_sessions.constEnd() && it->state == Online ? it->client_ptr : nullptr;
}

void MailEngine::readList()
{
    ImapClient *client_ptr = client(m_account);

    if (client_ptr == nullptr || m_folder.isEmpty())
    {
        return;
    }

    const int serial = ++m_listSerial;
    m_loading = true;
    m_listError.clear();
    emit listStateChanged();

    const int changes = m_changes;
    const auto result = [this, serial, changes](bool ok, const QString &message, const QList<MailHeader> &headers, int total)
    {
        if (serial != m_listSerial)
        {
            return;
        }

        // A mail was read, marked or moved in the meantime: this list would undo it on the screen
        if (ok && changes != m_changes)
        {
            readList();

            return;
        }

        showList(ok, message, headers, total);
    };

    if (m_search.isEmpty())
    {
        client_ptr->fetchNewest(m_folder, m_limit, result);
        client_ptr->updateUnseen(m_folder);
    }
    else
    {
        client_ptr->search(m_folder, m_search, MAX_RESULTS, result);
    }
}

void MailEngine::showList(bool ok, const QString &message, const QList<MailHeader> &headers, int total)
{
    m_loading = false;
    m_listError = ok ? QString() : message;

    if (ok)
    {
        const int role = currentRole();
        m_total = total;
        m_messages.setHeaders(headers, role == MailFolder::Sent || role == MailFolder::Drafts);
    }

    emit listStateChanged();
}

void MailEngine::touchSidebar()
{
    if (!m_sidebarTimer.isActive())
    {
        m_sidebarTimer.start();
    }
}

ImapClient::DoneCallback MailEngine::reportFailure()
{
    return [this](bool ok, const QString &message)
    {
        if (!ok)
        {
            emit notice(message);
        }
    };
}

void MailEngine::updateTimer()
{
    m_checkTimer.stop();

    if (m_settings_ptr->checkMinutes() > 0)
    {
        m_checkTimer.start(m_settings_ptr->checkMinutes() * 60000);
    }
}
