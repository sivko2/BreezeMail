#include "AiClient.h"

#include "SecureMemory.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSslConfiguration>

#include <algorithm>

#ifdef BREEZE_TEST
// Local copy of both services
static const char *const CLAUDE_URL = "https://localhost:21443";
static const char *const OPENAI_URL = "https://localhost:21443";
#else
// Service of Anthropic
static const char *const CLAUDE_URL = "https://api.anthropic.com";
// Service of OpenAI
static const char *const OPENAI_URL = "https://api.openai.com";
#endif

// Version of the interface of Anthropic
static const char *const CLAUDE_VERSION = "2026-10-21";
// Time for one answer, in milliseconds
static const int TIMEOUT_MS = 60000;
// Longest answer, in bytes
static const qint64 MAX_ANSWER = 2 * 1024 * 1024;
// Longest error text shown to the user, in characters
static const int MAX_ERROR = 200;

/*
 * Returns: Name of a service for the user.
 *
 * Parameters:
 * - engine: Service.
 */
static QString serviceName(int engine)
{
    return engine == Settings::LabelClaude ? QStringLiteral("Claude") : QStringLiteral("ChatGPT");
}

AiClient::AiClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_resolver_ptr(resolver_ptr)
    , m_serial(0)
{
    // Open connections still use the old route
    connect(settings_ptr, &Settings::routeChanged, this, [this]()
    {
        m_network.clearConnectionCache();
    });
}

void AiClient::label(int engine, const QString &key, const QString &model, const LabelInput &input, const Callback &callback)
{
    const bool claude = engine == Settings::LabelClaude;
    const QJsonObject body = claude ? LabelPrompt::claudeRequest(model, input) : LabelPrompt::openAiRequest(model, input);
    request(engine, key, claude ? QStringLiteral("/v1/messages") : QStringLiteral("/v1/responses"),
            QJsonDocument(body).toJson(QJsonDocument::Compact), [claude](const QJsonObject &answer, AiResult &result)
    {
        result.label = claude ? LabelPrompt::readClaude(answer) : LabelPrompt::readOpenAi(answer);
    }, callback);
}

void AiClient::write(int engine, const QString &key, const QString &model, const DraftInput &input, const Callback &callback)
{
    const bool claude = engine == Settings::LabelClaude;
    const QJsonObject body = claude ? DraftPrompt::claudeRequest(model, input) : DraftPrompt::openAiRequest(model, input);
    request(engine, key, claude ? QStringLiteral("/v1/messages") : QStringLiteral("/v1/responses"),
            QJsonDocument(body).toJson(QJsonDocument::Compact), [claude](const QJsonObject &answer, AiResult &result)
    {
        result.text = claude ? LabelPrompt::claudeText(answer) : LabelPrompt::openAiText(answer);
    }, callback);
}

void AiClient::listModels(int engine, const QString &key, const Callback &callback)
{
    const bool claude = engine == Settings::LabelClaude;
    request(engine, key, claude ? QStringLiteral("/v1/models?limit=100") : QStringLiteral("/v1/models"), QByteArray(),
            [claude](const QJsonObject &answer, AiResult &result)
    {
        // OpenAI also lists models for pictures, sound and programs, and old ones that cannot keep to a schema
        static const QRegularExpression chat(QStringLiteral("^gpt-\\d[\\w.]*(-[a-z]+)?$"));
        static const QRegularExpression special(QStringLiteral("^gpt-3|^gpt-4($|-)|audio|realtime|image|transcribe|tts|search|codex|instruct|latest|-pro"));

        for (const QJsonValue &value : answer.value(QLatin1String("data")).toArray())
        {
            const QJsonObject model = value.toObject();
            const QString id = model.value(QLatin1String("id")).toString();
            const bool structured = model.value(QLatin1String("capabilities")).toObject().value(QLatin1String("structured_outputs")).toObject()
                                        .value(QLatin1String("supported")).toBool(true);

            if (claude ? structured && !id.isEmpty() : chat.match(id).hasMatch() && !special.match(id).hasMatch())
            {
                result.models.append(id);
            }
        }

        // Anthropic lists the newest first already
        if (!claude)
        {
            std::sort(result.models.begin(), result.models.end(), std::greater<QString>());
        }
    }, callback);
}

void AiClient::cancel()
{
    ++m_serial;
    const QList<QPointer<QNetworkReply>> replies = m_replies;
    m_replies.clear();

    for (const QPointer<QNetworkReply> &reply_ptr : replies)
    {
        if (reply_ptr)
        {
            reply_ptr->abort();
        }
    }
}

void AiClient::request(int engine, const QString &key, const QString &path, const QByteArray &body,
                       const std::function<void(const QJsonObject &, AiResult &)> &read, const Callback &callback)
{
    const QString host = QUrl(QString::fromLatin1(engine == Settings::LabelClaude ? CLAUDE_URL : OPENAI_URL)).host();

    // A proxy resolves the name itself; "localhost" is this computer
    if (m_settings_ptr->route() != Settings::RouteDirect || host == QLatin1String("localhost"))
    {
        send(engine, key, path, body, QString(), read, callback);

        return;
    }

    const int serial = m_serial;
    m_resolver_ptr->resolve(host, this, [this, serial, engine, key, path, body, host, read, callback](const QList<QHostAddress> &addresses,
                                                                                                      const QString &error)
    {
        if (serial != m_serial)
        {
            return;
        }

        if (addresses.isEmpty())
        {
            AiResult result;
            result.temporary = true;
            result.error = tr("The address of %1 could not be found: %2").arg(host, error);
            callback(result);

            return;
        }

        send(engine, key, path, body, addresses.constFirst().toString(), read, callback);
    });
}

void AiClient::send(int engine, const QString &key, const QString &path, const QByteArray &body, const QString &address,
                    const std::function<void(const QJsonObject &, AiResult &)> &read, const Callback &callback)
{
    const bool claude = engine == Settings::LabelClaude;
    QUrl url(QString::fromLatin1(claude ? CLAUDE_URL : OPENAI_URL) + path);
    QNetworkRequest request;

    // The connection goes to the resolved address; certificate and request name the host
    if (!address.isEmpty())
    {
        request.setPeerVerifyName(url.host());
        request.setRawHeader("Host", url.host().toLatin1());
        url.setHost(address);
    }

    request.setUrl(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Accept-Language", "en");

    if (claude)
    {
        request.setRawHeader("x-api-key", key.toLatin1());
        request.setRawHeader("anthropic-version", CLAUDE_VERSION);
    }
    else
    {
        request.setRawHeader("Authorization", "Bearer " + key.toLatin1());
    }

    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    // The key must not follow a redirect to another host
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(TIMEOUT_MS);

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(m_settings_ptr->strictTls13() ? QSsl::TlsV1_3OrLater : QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    request.setSslConfiguration(ssl);

    m_network.setProxy(m_settings_ptr->proxy());
    QNetworkReply *reply_ptr = body.isEmpty() ? m_network.get(request) : m_network.post(request, body);
    m_replies.append(reply_ptr);
    connect(reply_ptr, &QNetworkReply::downloadProgress, reply_ptr, [reply_ptr](qint64 received, qint64)
    {
        if (received > MAX_ANSWER)
        {
            reply_ptr->abort();
        }
    });

    const int serial = m_serial;
    connect(reply_ptr, &QNetworkReply::finished, this, [this, reply_ptr, serial, engine, read, callback]()
    {
        reply_ptr->deleteLater();
        m_replies.removeAll(reply_ptr);

        if (serial != m_serial)
        {
            return;
        }

        QByteArray data = reply_ptr->readAll();
        const QJsonObject answer = QJsonDocument::fromJson(data).object();
        SecureMemory::wipe(data);
        const int status = reply_ptr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        AiResult result;

        if (status == 200 && !answer.isEmpty())
        {
            result.ok = true;
            read(answer, result);
            callback(result);

            return;
        }

        // No status: the service was not reached
        result.temporary = status == 0 || status == 200 || status == 408 || status == 409 || status == 429 || status >= 500;
        result.waitSeconds = reply_ptr->rawHeader("retry-after").toInt();
        const QString text = answer.value(QLatin1String("error")).toObject().value(QLatin1String("message")).toString().simplified().left(MAX_ERROR);

        if (status == 401)
        {
            // The text of the service may repeat a part of the key
            result.error = tr("%1 does not accept the API key.").arg(serviceName(engine));
        }
        else
        {
            result.error = tr("%1 reports: %2").arg(serviceName(engine), text.isEmpty() ? reply_ptr->errorString() : text);
        }

        callback(result);
    });
}
