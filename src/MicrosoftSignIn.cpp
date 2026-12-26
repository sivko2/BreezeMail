#include "MicrosoftSignIn.h"

#include "SecureMemory.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QTcpServer>
#include <QTcpSocket>

// Sign-in service for personal, work and school accounts
#ifdef BREEZE_TEST
static const char *const AUTHORITY = "https://localhost:21443/common/oauth2/v2.0/";
#else
static const char *const AUTHORITY = "https://login.microsoftonline.com/common/oauth2/v2.0/";
#endif

// Identifier Microsoft gave to BreezeMail (set in CMakeLists.txt). It is public, not a secret
static const char *const CLIENT_ID = BREEZE_MICROSOFT_CLIENT_ID;
// Rights: read and send mail, and stay signed in. Nothing else, not even the profile
static const char *const SCOPE = "https://outlook.office.com/IMAP.AccessAsUser.All https://outlook.office.com/SMTP.Send offline_access";
// Time the user has for signing in, in milliseconds
static const int USER_TIMEOUT_MS = 10 * 60 * 1000;
// Time for one request to Microsoft, in milliseconds
static const int REQUEST_TIMEOUT_MS = 30000;
// Longest request of the browser, in bytes
static const qint64 MAX_REQUEST = 32 * 1024;
// Longest answer of Microsoft, in bytes
static const qint64 MAX_ANSWER = 256 * 1024;

/*
 * Creates a random text that is allowed in addresses.
 *
 * Returns: 43 characters with 256 random bits.
 */
static QString randomText()
{
    return QString::fromLatin1(SecureMemory::randomBytes(32).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

/*
 * Encodes one field for an address or a form. QUrlQuery alone would leave "+" as it is.
 *
 * Parameters:
 * - query_ptr: Fields.
 * - name: Name of the field.
 * - value: Value.
 */
static void addField(QUrlQuery *query_ptr, const QString &name, const QString &value)
{
    query_ptr->addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(value)));
}

/*
 * Shortens an error text of Microsoft.
 *
 * Parameters:
 * - text: Error text, followed by numbers for Microsoft's support.
 *
 * Returns: The part that tells something to the user.
 */
static QString shortText(const QString &text)
{
    return text.section(QLatin1String("Trace ID:"), 0, 0).simplified();
}

MicrosoftSignIn::MicrosoftSignIn(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_resolver_ptr(resolver_ptr)
    , m_server_ptr(nullptr)
    , m_finished(false)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(USER_TIMEOUT_MS);
    connect(&m_timeout, &QTimer::timeout, this, [this]()
    {
        SignInResult result;
        result.error = tr("The sign-in in the browser was not finished in time.");
        finish(result);
    });
}

MicrosoftSignIn::~MicrosoftSignIn()
{
    SecureMemory::wipe(m_verifier);
}

bool MicrosoftSignIn::isAvailable()
{
    return CLIENT_ID[0] != '\0';
}

void MicrosoftSignIn::openBrowser(const QString &email)
{
    // Only programs on this computer can reach the port
    m_server_ptr = new QTcpServer(this);

    if (!m_server_ptr->listen(QHostAddress::LocalHost))
    {
        SignInResult result;
        result.error = tr("BreezeMail cannot wait for the browser: %1").arg(m_server_ptr->errorString());
        finish(result);

        return;
    }

    connect(m_server_ptr, &QTcpServer::newConnection, this, [this]()
    {
        while (QTcpSocket *socket_ptr = m_server_ptr->nextPendingConnection())
        {
            connect(socket_ptr, &QTcpSocket::disconnected, socket_ptr, &QObject::deleteLater);
            connect(socket_ptr, &QTcpSocket::readyRead, this, [this, socket_ptr]()
            {
                readBrowser(socket_ptr);
            });
        }
    });

    // Microsoft accepts any port, but only this spelling of the address
    m_redirect = QStringLiteral("http://localhost:%1").arg(m_server_ptr->serverPort());
    m_state = randomText();
    m_verifier = randomText();
    const QByteArray challenge = QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

    QUrlQuery query;
    addField(&query, QStringLiteral("client_id"), QString::fromLatin1(CLIENT_ID));
    addField(&query, QStringLiteral("response_type"), QStringLiteral("code"));
    addField(&query, QStringLiteral("response_mode"), QStringLiteral("query"));
    addField(&query, QStringLiteral("redirect_uri"), m_redirect);
    addField(&query, QStringLiteral("scope"), QString::fromLatin1(SCOPE));
    addField(&query, QStringLiteral("state"), m_state);
    addField(&query, QStringLiteral("code_challenge"), QString::fromLatin1(challenge));
    addField(&query, QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
    addField(&query, QStringLiteral("login_hint"), email);
    QUrl url(QString::fromLatin1(AUTHORITY) + QStringLiteral("authorize"));
    url.setQuery(query);
    m_timeout.start();

    if (!QDesktopServices::openUrl(url))
    {
        SignInResult result;
        result.error = tr("The browser could not be opened.");
        finish(result);
    }
}

void MicrosoftSignIn::refresh(const QString &refreshToken)
{
    QUrlQuery form;
    addField(&form, QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    addField(&form, QStringLiteral("refresh_token"), refreshToken);
    requestToken(form);
}

void MicrosoftSignIn::readBrowser(QTcpSocket *socket_ptr)
{
    // The request stays in the socket until it is complete
    const QByteArray request = socket_ptr->peek(MAX_REQUEST);

    if (!request.contains("\r\n\r\n"))
    {
        if (request.size() >= MAX_REQUEST)
        {
            socket_ptr->abort();
        }

        return;
    }

    socket_ptr->readAll();
    const QByteArrayList words = request.left(request.indexOf("\r\n")).split(' ');
    const QUrl url = words.size() == 3 && words.at(0) == "GET" ? QUrl::fromEncoded(words.at(1)) : QUrl();
    // Forms write a space as "+"
    const QUrlQuery query(url.query(QUrl::FullyEncoded).replace(QLatin1Char('+'), QLatin1String("%20")));
    const auto field = [&query](const char *name_ptr)
    {
        return query.queryItemValue(QString::fromLatin1(name_ptr), QUrl::FullyDecoded);
    };

    // Other pages and programs can call this port, too: only the answer to our question counts
    if (url.path() != QLatin1String("/") || m_finished || !m_server_ptr->isListening() || field("state") != m_state)
    {
        answerBrowser(socket_ptr, "404 Not Found", tr("This page belongs to BreezeMail and shows nothing."));

        return;
    }

    m_server_ptr->close();
    m_timeout.stop();
    const QString code = field("code");

    if (code.isEmpty())
    {
        answerBrowser(socket_ptr, "200 OK", tr("The sign-in was not completed. You can close this page and return to BreezeMail."));
        SignInResult result;
        result.error = field("error") == QLatin1String("access_denied")
            ? tr("The sign-in was cancelled or BreezeMail was not allowed to read your mail.")
            : tr("Microsoft reports: %1").arg(shortText(field("error_description")));
        finish(result);

        return;
    }

    answerBrowser(socket_ptr, "200 OK", tr("Done. You can close this page and return to BreezeMail."));
    QUrlQuery form;
    addField(&form, QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    addField(&form, QStringLiteral("code"), code);
    addField(&form, QStringLiteral("redirect_uri"), m_redirect);
    addField(&form, QStringLiteral("code_verifier"), m_verifier);
    requestToken(form);
}

void MicrosoftSignIn::answerBrowser(QTcpSocket *socket_ptr, const QByteArray &status, const QString &text)
{
    const QByteArray body = QStringLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>BreezeMail</title></head>"
                                           "<body style=\"font-family:Segoe UI,sans-serif;text-align:center;margin-top:20vh\">"
                                           "<h1 style=\"color:#1565c0\">BreezeMail</h1><p>%1</p></body></html>").arg(text.toHtmlEscaped()).toUtf8();
    socket_ptr->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + QByteArray::number(body.size())
                      + "\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\n"
                        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\nConnection: close\r\n\r\n" + body);
    socket_ptr->disconnectFromHost();
}

void MicrosoftSignIn::requestToken(QUrlQuery form)
{
    addField(&form, QStringLiteral("client_id"), QString::fromLatin1(CLIENT_ID));
    addField(&form, QStringLiteral("scope"), QString::fromLatin1(SCOPE));
    const QByteArray body = form.toString(QUrl::FullyEncoded).toLatin1();
    const QString host = QUrl(QString::fromLatin1(AUTHORITY)).host();

    // A proxy resolves the name itself; "localhost" is this computer
    if (m_settings_ptr->route() != Settings::RouteDirect || host == QLatin1String("localhost"))
    {
        post(body, QString());

        return;
    }

    m_resolver_ptr->resolve(host, this, [this, body, host](const QList<QHostAddress> &addresses, const QString &error)
    {
        if (addresses.isEmpty())
        {
            SignInResult result;
            result.error = tr("The address of %1 could not be found: %2").arg(host, error);
            finish(result);

            return;
        }

        post(body, addresses.constFirst().toString());
    });
}

void MicrosoftSignIn::post(const QByteArray &body, const QString &address)
{
    QUrl url(QString::fromLatin1(AUTHORITY) + QStringLiteral("token"));
    QNetworkRequest request;

    // The connection goes to the resolved address; certificate and request name the host
    if (!address.isEmpty())
    {
        request.setPeerVerifyName(url.host());
        request.setRawHeader("Host", url.host().toLatin1());
        url.setHost(address);
    }

    request.setUrl(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(REQUEST_TIMEOUT_MS);

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(m_settings_ptr->strictTls13() ? QSsl::TlsV1_3OrLater : QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    request.setSslConfiguration(ssl);

    m_network.setProxy(m_settings_ptr->proxy());
    QNetworkReply *reply_ptr = m_network.post(request, body);
    connect(reply_ptr, &QNetworkReply::downloadProgress, reply_ptr, [reply_ptr](qint64 received, qint64)
    {
        if (received > MAX_ANSWER)
        {
            reply_ptr->abort();
        }
    });
    connect(reply_ptr, &QNetworkReply::finished, this, [this, reply_ptr]()
    {
        reply_ptr->deleteLater();
        QByteArray answer = reply_ptr->readAll();
        const QJsonObject object = QJsonDocument::fromJson(answer).object();
        SecureMemory::wipe(answer);
        const QString code = object.value(QLatin1String("error")).toString();
        SignInResult result;

        if (reply_ptr->error() == QNetworkReply::NoError && code.isEmpty())
        {
            result.accessToken = object.value(QLatin1String("access_token")).toString();
            result.refreshToken = object.value(QLatin1String("refresh_token")).toString();
            result.seconds = object.value(QLatin1String("expires_in")).toInt();
        }

        if (result.accessToken.isEmpty())
        {
            // Without an error code Microsoft was not reached; the sign-in itself may still be good
            result.refused = code == QLatin1String("invalid_grant") || code == QLatin1String("interaction_required")
                || code == QLatin1String("consent_required");
            const QString text = shortText(object.value(QLatin1String("error_description")).toString());
            result.error = !text.isEmpty() ? tr("Microsoft reports: %1").arg(text)
                : tr("Microsoft's sign-in service cannot be reached: %1").arg(reply_ptr->errorString());
        }

        finish(result);
    });
}

void MicrosoftSignIn::finish(const SignInResult &result)
{
    if (m_finished)
    {
        return;
    }

    m_finished = true;
    m_timeout.stop();

    if (m_server_ptr != nullptr)
    {
        m_server_ptr->close();
    }

    // From the event loop: the caller finishes its own work first
    QMetaObject::invokeMethod(this, [this, result]()
    {
        emit finished(result);
    }, Qt::QueuedConnection);
}
