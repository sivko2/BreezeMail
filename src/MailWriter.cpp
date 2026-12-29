#include "MailWriter.h"

#include "LocalLabeler.h"
#include "MailEngine.h"
#include "ModelStore.h"
#include "SecureMemory.h"

MailWriter::MailWriter(MailEngine *mail_ptr, ModelStore *store_ptr, LocalLabeler *local_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_mail_ptr(mail_ptr)
    , m_store_ptr(store_ptr)
    , m_local_ptr(local_ptr)
    , m_client(mail_ptr->settings(), mail_ptr->resolver())
{
    // "Burn" leaves no work behind
    connect(mail_ptr, &MailEngine::forgetRequested, this, [this](const QString &account)
    {
        if (account.isEmpty())
        {
            const QStringList tokens = m_jobs.keys();

            for (const QString &token : tokens)
            {
                cancel(token);
            }
        }
    });
}

MailWriter::~MailWriter()
{
    for (const Stop &stop : std::as_const(m_jobs))
    {
        *stop = true;
    }
}

bool MailWriter::ready(int engine) const
{
    if (engine == Settings::LabelLocal)
    {
        return m_store_ptr->supported() && m_store_ptr->installed();
    }

    return engine != Settings::LabelOff && engine != Settings::LabelBuiltIn && !m_mail_ptr->settings()->labelKey(engine).isEmpty();
}

QList<int> MailWriter::engines() const
{
    QList<int> result;

    // The most private one comes before the services
    for (const int engine : { m_mail_ptr->settings()->labelEngine(), int(Settings::LabelLocal), int(Settings::LabelClaude), int(Settings::LabelOpenAi) })
    {
        if (!result.contains(engine) && ready(engine))
        {
            result.append(engine);
        }
    }

    return result;
}

int MailWriter::maxWishes() const
{
    return DraftPrompt::MAX_WISHES;
}

void MailWriter::write(const QString &token, const QVariantMap &values)
{
    cancel(token);
    const int engine = values.value(QStringLiteral("engine")).toInt();

    // Removed since the question
    if (!ready(engine))
    {
        emit finished(token, false, tr("The language model is not set up any more."));

        return;
    }

    DraftInput input;
    input.kind = static_cast<DraftInput::Kind>(qBound(0, values.value(QStringLiteral("kind")).toInt(), int(DraftInput::Forward)));
    input.style = static_cast<DraftInput::Style>(qBound(0, values.value(QStringLiteral("style")).toInt(), int(DraftInput::Formal)));
    input.size = static_cast<DraftInput::Size>(qBound(0, values.value(QStringLiteral("size")).toInt(), int(DraftInput::Large)));
    input.own = values.value(QStringLiteral("own")).toBool();
    input.isSigned = values.value(QStringLiteral("signed")).toBool();
    input.fromName = values.value(QStringLiteral("name")).toString();
    input.subject = values.value(QStringLiteral("subject")).toString();
    input.text = values.value(QStringLiteral("text")).toString();
    input.wishes = values.value(QStringLiteral("wishes")).toString();

    const Stop stop = std::make_shared<std::atomic_bool>(false);
    m_jobs.insert(token, stop);
    const auto done = [this, token, stop](const AiResult &result)
    {
        // Given up, or asked again meanwhile
        if (m_jobs.value(token) != stop)
        {
            return;
        }

        m_jobs.remove(token);
        const QString text = DraftPrompt::clean(result.text);

        if (!result.ok)
        {
            emit finished(token, false, result.error);
        }
        else if (text.isEmpty())
        {
            emit finished(token, false, tr("The language model wrote no usable text."));
        }
        else
        {
            emit finished(token, true, text);
        }
    };

    if (engine == Settings::LabelLocal)
    {
        m_local_ptr->write(m_store_ptr->path(), m_store_ptr->info(), input, stop, done);

        return;
    }

    QString key = m_mail_ptr->settings()->labelKey(engine);
    m_client.write(engine, key, m_mail_ptr->settings()->labelModel(engine), input, done);
    SecureMemory::wipe(key);
}

void MailWriter::cancel(const QString &token)
{
    const Stop stop = m_jobs.take(token);

    if (stop)
    {
        *stop = true;
    }

    // Requests have no names, so they end with the last text
    if (m_jobs.isEmpty())
    {
        m_client.cancel();
    }
}
