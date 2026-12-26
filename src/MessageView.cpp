#include "MessageView.h"

#include "DraftPrompt.h"
#include "HtmlSanitizer.h"
#include "ImageLoader.h"
#include "MailEngine.h"

#include <QFile>
#include <QLocale>
#include <QUrl>

/*
 * Puts "> " before every line.
 *
 * Parameters:
 * - text: Text.
 *
 * Returns: Quoted text.
 */
static QString quoted(const QString &text)
{
    QStringList lines = text.trimmed().split(QLatin1Char('\n'));

    for (QString &line : lines)
    {
        line = (line.startsWith(QLatin1Char('>')) ? QStringLiteral(">") : QStringLiteral("> ")) + line;
    }

    return lines.join(QLatin1Char('\n'));
}

/*
 * Puts "Re:" or "Fwd:" before a subject unless it is there already.
 *
 * Parameters:
 * - prefix: Prefix with colon.
 * - subject: Subject.
 *
 * Returns: New subject.
 */
static QString withPrefix(const QString &prefix, const QString &subject)
{
    return subject.startsWith(prefix, Qt::CaseInsensitive) ? subject : prefix + QLatin1Char(' ') + subject;
}

MessageView::MessageView(QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_uid(0)
    , m_serial(0)
    , m_loading(false)
    , m_loaded(false)
    , m_flagged(false)
    , m_trackers(0)
{
    // "Burn" and removed accounts leave no open mail behind
    connect(MailEngine::instance(), &MailEngine::forgetRequested, this, [this](const QString &account)
    {
        if (account.isEmpty() || account == m_account)
        {
            clear();
        }
    });
    connect(MailEngine::instance(), &MailEngine::flaggedChanged, this, [this](const QString &account, const QString &folder, quint32 uid, bool on)
    {
        if (account == m_account && folder == m_folder && uid == m_uid)
        {
            setFlagged(on);
        }
    });
    // Another program may have changed the flag: a list read anew knows it
    connect(MailEngine::instance(), &MailEngine::listStateChanged, this, [this]()
    {
        setFlagged(MailEngine::instance()->isFlagged(m_account, m_folder, m_uid, m_flagged));
    });
}

MessageView::~MessageView()
{
    blockSignals(true);
    clear();
}

void MessageView::load(const QString &account, const QString &folder, quint32 uid)
{
    if (account == m_account && folder == m_folder && uid == m_uid && (m_loading || m_loaded))
    {
        return;
    }

    clear();
    m_account = account;
    m_folder = folder;
    m_uid = uid;
    m_loading = true;
    setFlagged(MailEngine::instance()->isFlagged(account, folder, uid, false));
    emit changed();

    const int serial = m_serial;
    QPointer<MessageView> guard(this);
    MailEngine::instance()->fetchMessage(account, folder, uid, [guard, serial](bool ok, const QString &error, const QByteArray &raw)
    {
        if (!guard || guard->m_serial != serial)
        {
            return;
        }

        guard->m_loading = false;

        if (!ok)
        {
            guard->m_error = error;
            emit guard->changed();

            return;
        }

        guard->m_message = Mime::parse(raw);
        guard->m_loaded = true;
        guard->render();
        MailEngine *engine_ptr = MailEngine::instance();
        engine_ptr->setSeen(guard->m_account, guard->m_folder, guard->m_uid, true);

        if (!guard->m_remoteImages.isEmpty() && engine_ptr->contacts()->isTrusted(guard->fromEmail()))
        {
            guard->loadImages();
        }
    });
}

void MessageView::clear()
{
    ++m_serial;
    delete m_loader_ptr;

    for (const QString &address : std::as_const(m_images))
    {
        MailEngine::instance()->images()->remove(address);
    }

    m_images.clear();
    m_message = MailMessage();
    m_account.clear();
    m_folder.clear();
    m_uid = 0;
    m_loading = false;
    m_loaded = false;
    m_error.clear();
    m_html.clear();
    m_remoteImages.clear();
    m_trackers = 0;
    setFlagged(false);
    emit changed();
}

void MessageView::loadImages()
{
    MailEngine *engine_ptr = MailEngine::instance();

    if (m_loader_ptr || m_remoteImages.isEmpty() || engine_ptr->settings()->blockRemoteContent())
    {
        return;
    }

    m_loader_ptr = engine_ptr->createImageLoader(this);
    connect(m_loader_ptr, &ImageLoader::finished, this, [this](const QHash<QString, QByteArray> &images)
    {
        for (auto it = images.constBegin(); it != images.constEnd(); ++it)
        {
            const QString address = MailEngine::instance()->images()->add(it.value());

            if (!address.isEmpty())
            {
                m_images.insert(it.key(), address);
            }
        }

        m_loader_ptr->deleteLater();
        m_loader_ptr = nullptr;
        render();
        // The user has decided: missing pictures are not offered again
        m_remoteImages.clear();
        emit changed();
    });
    m_loader_ptr->load(m_remoteImages);
    emit changed();
}

void MessageView::trustSender()
{
    const MailAddress sender = m_message.from.value(0);
    MailEngine::instance()->contacts()->save(QString(), sender.name, sender.email, true);
    loadImages();
}

QString MessageView::saveAttachment(int index, const QUrl &target) const
{
    const QList<MailAttachment> list = visibleAttachments();

    if (index < 0 || index >= list.size() || !target.isLocalFile())
    {
        return tr("The attachment cannot be saved there.");
    }

    QFile file(target.toLocalFile());

    if (!file.open(QIODevice::WriteOnly) || file.write(list.at(index).data) != list.at(index).data.size())
    {
        return tr("The attachment cannot be saved: %1").arg(file.errorString());
    }

    file.close();

    // Mark of the web: SmartScreen and Office protect the user when the file is opened
    QFile zone(target.toLocalFile() + QStringLiteral(":Zone.Identifier"));

    if (zone.open(QIODevice::WriteOnly))
    {
        zone.write("[ZoneTransfer]\r\nZoneId=3\r\n");
    }

    return QString();
}

QString MessageView::openAttachment(int index) const
{
    const QList<MailAttachment> list = visibleAttachments();

    // The mail may have changed while the question was open
    return MailEngine::instance()->opener()->open(list.value(index));
}

QVariantMap MessageView::answer(const QString &mode) const
{
    MailEngine *engine_ptr = MailEngine::instance();
    // Like a new mail: nothing tells that it was forwarded
    const bool original = mode == QLatin1String("forwardOriginal");
    const bool forward = original || mode == QLatin1String("forward");
    const QString own = engine_ptr->accountEmail(m_account);
    const QString text = m_message.text.trimmed().isEmpty() ? HtmlSanitizer::toPlainText(m_message.html) : m_message.text;
    QVariantMap result;
    result[QStringLiteral("account")] = m_account;
    const bool fromMe = fromEmail().compare(own, Qt::CaseInsensitive) == 0;

    // What a language model may read when the user wants a text from it (see MailWriter::write)
    if (!original)
    {
        const DraftInput::Kind kind = forward ? DraftInput::Forward : mode == QLatin1String("replyAll") ? DraftInput::ReplyAll : DraftInput::Reply;
        result[QStringLiteral("source")] = QVariantMap { { QStringLiteral("kind"), int(kind) }, { QStringLiteral("own"), fromMe },
                                                         { QStringLiteral("name"), m_message.from.value(0).name },
                                                         { QStringLiteral("subject"), m_message.subject }, { QStringLiteral("text"), text } };
    }

    if (forward)
    {
        QVariantList attachments;

        for (const MailAttachment &attachment : visibleAttachments())
        {
            attachments.append(engine_ptr->keepAttachment(attachment));
        }

        if (original)
        {
            result[QStringLiteral("subject")] = m_message.subject;
            result[QStringLiteral("body")] = text.trimmed();
            result[QStringLiteral("asNew")] = true;
            result[QStringLiteral("attachments")] = attachments;

            return result;
        }

        QString body = QStringLiteral("\n\n---------- ") + tr("Forwarded mail") + QStringLiteral(" ----------\n");
        body += tr("From: %1").arg(from()) + QLatin1Char('\n') + tr("Date: %1").arg(date()) + QLatin1Char('\n');
        body += tr("Subject: %1").arg(subject()) + QLatin1Char('\n') + tr("To: %1").arg(to()) + QStringLiteral("\n\n") + text.trimmed();
        result[QStringLiteral("subject")] = withPrefix(QStringLiteral("Fwd:"), m_message.subject);
        result[QStringLiteral("body")] = body;
        result[QStringLiteral("attachments")] = attachments;

        return result;
    }

    // An answer to an own mail goes to its recipients again
    QList<MailAddress> to = fromMe ? m_message.to : (m_message.replyTo.isEmpty() ? m_message.from : m_message.replyTo);
    QList<MailAddress> cc;

    if (mode == QLatin1String("replyAll"))
    {
        QStringList known { own.toLower() };

        for (const MailAddress &address : std::as_const(to))
        {
            known.append(address.email.toLower());
        }

        for (const MailAddress &address : m_message.to + m_message.cc)
        {
            if (!known.contains(address.email.toLower()))
            {
                known.append(address.email.toLower());
                cc.append(address);
            }
        }
    }

    result[QStringLiteral("to")] = Mime::joinAddresses(to);
    result[QStringLiteral("cc")] = Mime::joinAddresses(cc);
    result[QStringLiteral("subject")] = withPrefix(QStringLiteral("Re:"), m_message.subject);
    result[QStringLiteral("body")] = QStringLiteral("\n\n") + tr("On %1, %2 wrote:").arg(date(), fromName()) + QLatin1Char('\n') + quoted(text);
    result[QStringLiteral("inReplyTo")] = m_message.messageId;
    result[QStringLiteral("references")] = (m_message.references + QLatin1Char(' ') + m_message.messageId).trimmed();
    result[QStringLiteral("originalFolder")] = m_folder;
    result[QStringLiteral("originalUid")] = m_uid;

    return result;
}

bool MessageView::loading() const
{
    return m_loading;
}

bool MessageView::loaded() const
{
    return m_loaded;
}

QString MessageView::error() const
{
    return m_error;
}

QString MessageView::subject() const
{
    return m_message.subject;
}

QString MessageView::from() const
{
    return Mime::joinAddresses(m_message.from);
}

QString MessageView::fromEmail() const
{
    return m_message.from.value(0).email;
}

QString MessageView::fromName() const
{
    const MailAddress sender = m_message.from.value(0);

    return sender.name.isEmpty() ? sender.email : sender.name;
}

QString MessageView::to() const
{
    return Mime::joinAddresses(m_message.to);
}

QString MessageView::cc() const
{
    return Mime::joinAddresses(m_message.cc);
}

QString MessageView::date() const
{
    return m_message.date.isValid() ? QLocale().toString(m_message.date, tr("ddd, d MMM yyyy, HH:mm", "Date format: short weekday, day, short month, year and time")) : QString();
}

bool MessageView::isHtml() const
{
    return !m_message.html.isEmpty();
}

QString MessageView::html() const
{
    return m_html;
}

QVariantList MessageView::attachments() const
{
    QVariantList result;

    for (const MailAttachment &attachment : visibleAttachments())
    {
        result.append(QVariantMap { { QStringLiteral("name"), attachment.name }, { QStringLiteral("viewable"), Mime::isViewable(attachment.name) },
                                    { QStringLiteral("size"), QLocale().formattedDataSize(attachment.data.size(), 1, QLocale::DataSizeTraditionalFormat) } });
    }

    return result;
}

int MessageView::blockedImages() const
{
    return static_cast<int>(m_remoteImages.size());
}

int MessageView::trackers() const
{
    return m_trackers;
}

bool MessageView::loadingImages() const
{
    return !m_loader_ptr.isNull();
}

bool MessageView::flagged() const
{
    return m_flagged;
}

void MessageView::setFlagged(bool on)
{
    if (on != m_flagged)
    {
        m_flagged = on;
        emit flaggedChanged();
    }
}

void MessageView::render()
{
    if (m_message.html.isEmpty())
    {
        m_html = HtmlSanitizer::fromPlainText(m_message.text);
        emit changed();

        return;
    }

    MailEngine *engine_ptr = MailEngine::instance();
    SanitizerOptions options;
    options.isTracker = [engine_ptr](const QString &host)
    {
        return !engine_ptr->filter().category(host).isEmpty();
    };
    options.loadedImage = [this](const QString &url)
    {
        return m_images.value(url);
    };
    options.embeddedImage = [this, engine_ptr](const QString &source)
    {
        if (m_images.contains(source))
        {
            return m_images.value(source);
        }

        QByteArray data;

        if (source.startsWith(QLatin1String("cid:"), Qt::CaseInsensitive))
        {
            const QString id = QUrl::fromPercentEncoding(source.mid(4).toUtf8());

            for (const MailAttachment &attachment : std::as_const(m_message.attachments))
            {
                if (attachment.contentId == id)
                {
                    data = attachment.data;
                }
            }
        }
        else if (source.left(100).contains(QLatin1String(";base64,"), Qt::CaseInsensitive))
        {
            data = QByteArray::fromBase64(source.mid(source.indexOf(QLatin1Char(',')) + 1).toLatin1());
        }

        const QString address = data.isEmpty() ? QString() : engine_ptr->images()->add(data);

        if (!address.isEmpty())
        {
            m_images.insert(source, address);
        }

        return address;
    };

    const SanitizedHtml clean = HtmlSanitizer::sanitize(m_message.html, options);
    m_html = clean.html;
    m_remoteImages = clean.remoteImages;
    m_trackers = clean.trackers;
    emit changed();
}

QList<MailAttachment> MessageView::visibleAttachments() const
{
    QList<MailAttachment> result;

    for (const MailAttachment &attachment : m_message.attachments)
    {
        if (!attachment.embedded)
        {
            result.append(attachment);
        }
    }

    return result;
}
