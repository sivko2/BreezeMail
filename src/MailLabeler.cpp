#include "MailLabeler.h"

#include "HtmlSanitizer.h"
#include "MailEngine.h"
#include "SecureMemory.h"

// Number of newest mails of the list that are labelled; limits the costs
static const int MAX_ROWS = 50;
// Part of a mail that is read from the mail server for it, in bytes
static const qint64 MAX_BYTES = 64 * 1024;
// Tries for one mail
static const int MAX_TRIES = 3;
// Shortest and longest pause before a new try, in seconds
static const int MIN_PAUSE_S = 20;
static const int MAX_PAUSE_S = 600;

MailLabeler::MailLabeler(MailEngine *mail_ptr, ModelStore *store_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_mail_ptr(mail_ptr)
    , m_store_ptr(store_ptr)
    , m_client(mail_ptr->settings(), mail_ptr->resolver())
    , m_engine(mail_ptr->settings()->labelEngine())
    , m_busy(false)
    , m_stopped(false)
    , m_serial(0)
    , m_checking(false)
    , m_failed(false)
{
    m_pause.setSingleShot(true);
    connect(&m_pause, &QTimer::timeout, this, &MailLabeler::next);
    connect(mail_ptr, &MailEngine::listStateChanged, this, &MailLabeler::scan);
    connect(mail_ptr->settings(), &Settings::labelEngineChanged, this, [this]()
    {
        // Labels of another service, or of none, are not mixed
        m_engine = m_mail_ptr->settings()->labelEngine();
        m_labels.clear();
        m_models.clear();
        m_local.unload();
        restart();
    });
    connect(store_ptr, &ModelStore::releaseRequested, this, [this]()
    {
        drop();
        m_local.unload();
    });
    connect(store_ptr, &ModelStore::modelChanged, this, [this]()
    {
        if (m_engine == Settings::LabelLocal)
        {
            restart();
        }
    });
    // "Burn" and removed accounts leave no label behind
    connect(mail_ptr, &MailEngine::forgetRequested, this, [this](const QString &account)
    {
        const QString prefix = account.isEmpty() ? QString() : account + QLatin1Char('\n');
        m_labels.removeIf([prefix](QHash<QString, Mark>::iterator it)
        {
            return it.key().startsWith(prefix);
        });
        drop();
        m_local.unload();
        emit changed();
    });
}

QString MailLabeler::keyOf(const Job &job)
{
    return job.account + QLatin1Char('\n') + job.folder + QLatin1Char('\n') + QString::number(job.uid);
}

QString MailLabeler::apiKey() const
{
    return m_engine == Settings::LabelOff ? QString() : m_mail_ptr->settings()->labelKey(m_engine);
}

void MailLabeler::setKey(const QString &key)
{
    if (m_engine != Settings::LabelClaude && m_engine != Settings::LabelOpenAi)
    {
        return;
    }

    m_models.clear();

    if (!m_mail_ptr->settings()->setLabelKey(m_engine, key.simplified().remove(QLatin1Char(' '))))
    {
        m_failed = true;
        m_status = tr("The key could not be encrypted and was not saved.");
        emit changed();

        return;
    }

    restart();
    loadModels();
}

void MailLabeler::loadModels()
{
    QString key = apiKey();

    if (key.isEmpty() || m_checking)
    {
        return;
    }

    m_checking = true;
    m_failed = false;
    m_status = tr("Checking the key...");
    emit changed();
    m_client.listModels(m_engine, key, [this](const AiResult &result)
    {
        m_checking = false;
        m_failed = !result.ok;
        m_status = result.ok ? tr("The key works.") : result.error;

        if (result.ok)
        {
            m_models = result.models;
        }

        emit changed();
    });
    SecureMemory::wipe(key);
}

LocalLabeler *MailLabeler::local()
{
    return &m_local;
}

bool MailLabeler::hasKey() const
{
    return !apiKey().isEmpty();
}

bool MailLabeler::ready() const
{
    if (m_engine == Settings::LabelBuiltIn)
    {
        return LabelModel::available();
    }

    return m_engine == Settings::LabelLocal ? m_store_ptr->supported() && m_store_ptr->installed() : hasKey();
}

QString MailLabeler::model() const
{
    return m_mail_ptr->settings()->labelModel(m_engine);
}

void MailLabeler::setModel(const QString &value)
{
    if (!value.isEmpty() && value != model())
    {
        m_mail_ptr->settings()->setLabelModel(m_engine, value);
        restart();
    }
}

QStringList MailLabeler::models() const
{
    QStringList result = m_models;

    if (!model().isEmpty() && !result.contains(model()))
    {
        result.prepend(model());
    }

    return result;
}

bool MailLabeler::checking() const
{
    return m_checking;
}

QString MailLabeler::status() const
{
    return m_status;
}

bool MailLabeler::failed() const
{
    return m_failed;
}

void MailLabeler::drop()
{
    ++m_serial;
    m_client.cancel();
    m_local.cancel();
    m_pause.stop();
    m_queue.clear();
    m_busy = false;
    m_checking = false;
    const QStringList done = m_labels.keys();
    m_asked = QSet<QString>(done.cbegin(), done.cend());
}

void MailLabeler::restart()
{
    drop();
    m_stopped = false;
    m_failed = false;
    m_status.clear();
    emit changed();
    scan();
}

void MailLabeler::scan()
{
    MessageListModel *list_ptr = m_mail_ptr->messages();
    Job job;
    job.account = m_mail_ptr->currentAccount();
    job.folder = m_mail_ptr->currentFolder();
    const bool collect = m_engine != Settings::LabelOff && !m_stopped && !m_mail_ptr->loading() && m_mail_ptr->currentRole() == MailFolder::Inbox
        && ready();

    for (int row = 0; row < list_ptr->count(); ++row)
    {
        const QModelIndex index = list_ptr->index(row);
        job.uid = index.data(MessageListModel::UidRole).toUInt();
        const QString key = keyOf(job);
        const Mark mark = m_labels.value(key);

        if (index.data(MessageListModel::LabelRole).toInt() != mark.label || index.data(MessageListModel::SureRole).toInt() != mark.sure)
        {
            list_ptr->update(job.uid, [mark](MailHeader &header)
            {
                header.label = mark.label;
                header.sure = mark.sure;
            });
        }

        if (collect && row < MAX_ROWS && !index.data(MessageListModel::SeenRole).toBool() && !m_asked.contains(key))
        {
            m_asked.insert(key);
            m_queue.append(job);
        }
    }

    next();
}

void MailLabeler::next()
{
    if (m_busy || m_stopped || m_queue.isEmpty() || m_pause.isActive())
    {
        return;
    }

    m_busy = true;
    const Job job = m_queue.takeFirst();
    const int serial = m_serial;
    m_mail_ptr->fetchMessage(job.account, job.folder, job.uid, [this, job, serial](bool ok, const QString &, const QByteArray &raw)
    {
        if (serial != m_serial)
        {
            return;
        }

        if (!ok)
        {
            // Deleted or signed out meanwhile; the next list finds it again when it still exists
            m_asked.remove(keyOf(job));
            m_busy = false;
            next();

            return;
        }

        const MailMessage message = Mime::parse(raw);
        const MailAddress sender = message.from.value(0);
        LabelInput input;
        input.fromName = sender.name;
        input.fromEmail = sender.email;
        input.subject = message.subject;
        input.text = message.text.trimmed().isEmpty() ? HtmlSanitizer::toPlainText(message.html) : message.text;
        input.known = m_mail_ptr->contacts()->contains(sender.email);
        LabelPrompt::readHeaders(raw, input);
        const auto done = [this, job](const AiResult &result)
        {
            finish(job, result);
        };

        if (m_engine == Settings::LabelBuiltIn)
        {
            m_local.classify(input, done);

            return;
        }

        if (m_engine == Settings::LabelLocal)
        {
            m_local.label(m_store_ptr->path(), m_store_ptr->info(), input, done);

            return;
        }

        QString key = apiKey();
        m_client.label(m_engine, key, model(), input, done);
        SecureMemory::wipe(key);
    }, MAX_BYTES);
}

void MailLabeler::finish(const Job &job, const AiResult &result)
{
    m_busy = false;

    if (result.ok)
    {
        if (m_failed)
        {
            m_failed = false;
            m_status.clear();
            emit changed();
        }

        m_labels.insert(keyOf(job), { result.label, result.sure });
        scan();

        return;
    }

    m_failed = true;
    m_status = result.error;
    emit changed();

    if (!result.temporary)
    {
        // A wrong key or model does not get better: told once, tried again after a change in the settings
        m_stopped = true;
        emit m_mail_ptr->notice(tr("Mails are not labelled. %1").arg(result.error));

        return;
    }

    Job again = job;
    ++again.tries;

    if (again.tries < MAX_TRIES)
    {
        m_queue.prepend(again);
    }

    m_pause.start(qBound(MIN_PAUSE_S, result.waitSeconds, MAX_PAUSE_S) * 1000);
}
