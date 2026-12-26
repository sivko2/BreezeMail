#include "ImageLoader.h"

#include <QHostAddress>
#include <QNetworkReply>
#include <QSslConfiguration>

// Largest number of pictures loaded for one mail
static const int MAX_IMAGES = 200;
// Pictures loaded at the same time
static const int MAX_PARALLEL = 6;
// Largest picture, in bytes
static const qint64 MAX_SIZE = 15 * 1024 * 1024;
// Largest number of redirects
static const int MAX_REDIRECTS = 4;
// Time for one picture, in milliseconds
static const int TIMEOUT_MS = 20000;
// Program name in requests: it does not tell more than that a program asks
static const char *const USER_AGENT = "Mozilla/5.0";

/*
 * Tells whether an address belongs to the public internet. A mail must not make
 * BreezeMail talk to a router or another device of the local network.
 *
 * Parameters:
 * - address: IP address.
 *
 * Returns: True for public addresses.
 */
static bool isPublic(const QHostAddress &address)
{
    bool mapped = false;
    const quint32 v4 = address.toIPv4Address(&mapped);

    // IPv4 addresses written as IPv6 are judged as IPv4
    const QHostAddress plain = mapped ? QHostAddress(v4) : address;

    return plain.isGlobal() && !plain.isPrivateUse() && !plain.isLoopback() && !plain.isMulticast();
}

ImageLoader::ImageLoader(Settings *settings_ptr, DohResolver *resolver_ptr, const RequestFilter *filter_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_resolver_ptr(resolver_ptr)
    , m_filter_ptr(filter_ptr)
    , m_running(0)
{
    m_network.setProxy(m_settings_ptr->proxy());
    m_network.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
}

void ImageLoader::load(const QStringList &urls)
{
    m_waiting = urls.mid(0, MAX_IMAGES);
    // An extra count keeps finished() back until all requests were started
    ++m_running;
    done();
}

void ImageLoader::request(const QString &original, const QUrl &url, int redirects)
{
    const QString host = url.host();

    if (url.scheme() != QLatin1String("https") || host.isEmpty() || !m_filter_ptr->category(host).isEmpty()
        || host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
    {
        done();

        return;
    }

    const QHostAddress literal(host);

    if (!literal.isNull())
    {
        if (isPublic(literal))
        {
            get(original, url, QString(), redirects);
        }
        else
        {
            done();
        }

        return;
    }

    if (m_settings_ptr->route() != Settings::RouteDirect)
    {
        get(original, url, QString(), redirects);

        return;
    }

    m_resolver_ptr->resolve(host, this, [this, original, url, redirects](const QList<QHostAddress> &addresses, const QString &)
    {
        for (const QHostAddress &address : addresses)
        {
            if (isPublic(address))
            {
                get(original, url, address.toString(), redirects);

                return;
            }
        }

        done();
    });
}

void ImageLoader::get(const QString &original, const QUrl &url, const QString &address, int redirects)
{
    QUrl target = url;
    target.setFragment(QString());
    QNetworkRequest request;

    // The connection goes to the resolved address; certificate and request name the host
    if (!address.isEmpty())
    {
        const QString host = QString::fromLatin1(QUrl::toAce(url.host()));
        target.setHost(address);
        request.setPeerVerifyName(host);
        request.setRawHeader("Host", (url.port() > 0 ? QStringLiteral("%1:%2").arg(host).arg(url.port()) : host).toLatin1());
    }

    request.setUrl(target);
    request.setRawHeader("User-Agent", USER_AGENT);
    request.setRawHeader("Accept", "image/png,image/jpeg,image/gif");
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(TIMEOUT_MS);

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(m_settings_ptr->strictTls13() ? QSsl::TlsV1_3OrLater : QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    request.setSslConfiguration(ssl);

    QNetworkReply *reply_ptr = m_network.get(request);
    connect(reply_ptr, &QNetworkReply::downloadProgress, reply_ptr, [reply_ptr](qint64 received, qint64 total)
    {
        if (received > MAX_SIZE || total > MAX_SIZE)
        {
            reply_ptr->abort();
        }
    });
    connect(reply_ptr, &QNetworkReply::finished, this, [this, reply_ptr, original, url, redirects]()
    {
        reply_ptr->deleteLater();
        const QByteArray location = reply_ptr->rawHeader("Location");

        if (reply_ptr->error() == QNetworkReply::NoError && !location.isEmpty() && redirects < MAX_REDIRECTS)
        {
            // Relative redirects belong to the named host, not to its IP address
            this->request(original, url.resolved(QUrl::fromEncoded(location)), redirects + 1);

            return;
        }

        if (reply_ptr->error() == QNetworkReply::NoError)
        {
            m_images.insert(original, reply_ptr->readAll());
        }

        done();
    });
}

void ImageLoader::done()
{
    --m_running;

    while (m_running < MAX_PARALLEL && !m_waiting.isEmpty())
    {
        const QString address = m_waiting.takeFirst();
        ++m_running;
        // Started from the event loop: a refused address finishes at once
        QMetaObject::invokeMethod(this, [this, address]()
        {
            request(address, QUrl(address), 0);
        }, Qt::QueuedConnection);
    }

    if (m_running == 0)
    {
        emit finished(m_images);
    }
}
