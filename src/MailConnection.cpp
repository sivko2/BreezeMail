#include "MailConnection.h"

#include <QCryptographicHash>
#include <QSslCertificate>
#include <QSslCipher>
#include <QSslConfiguration>

// Time for connecting and the TLS handshake, in milliseconds (Tor is slow)
static const int CONNECT_TIMEOUT_MS = 45000;

/*
 * Describes a certificate.
 *
 * Parameters:
 * - certificate: Certificate.
 *
 * Returns: Values for the certificate dialog.
 */
static QVariantMap describe(const QSslCertificate &certificate)
{
    const QStringList names = certificate.subjectAlternativeNames().values(QSsl::DnsEntry);

    return
    {
        { QStringLiteral("subject"), certificate.subjectDisplayName() },
        { QStringLiteral("issuer"), certificate.issuerDisplayName() },
        { QStringLiteral("names"), names.mid(0, 8).join(QStringLiteral(", ")) },
        { QStringLiteral("from"), certificate.effectiveDate().toLocalTime().toString(QStringLiteral("d. M. yyyy")) },
        { QStringLiteral("until"), certificate.expiryDate().toLocalTime().toString(QStringLiteral("d. M. yyyy")) },
        { QStringLiteral("fingerprint"), QString::fromLatin1(certificate.digest(QCryptographicHash::Sha256).toHex(':')).toUpper() }
    };
}

MailConnection::MailConnection(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_resolver_ptr(resolver_ptr)
    , m_socket_ptr(nullptr)
    , m_port(0)
    , m_startTls(false)
    , m_serial(0)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(CONNECT_TIMEOUT_MS);
    connect(&m_timeout, &QTimer::timeout, this, [this]()
    {
        fail(tr("%1 does not answer.").arg(m_host));
    });
}

void MailConnection::open(const QString &host, int port, bool startTls)
{
    close();
    m_host = host.trimmed();
    m_port = port;
    m_startTls = startTls;
    m_timeout.start();

    // A proxy resolves the name itself; addresses need no resolver, and "localhost" is this computer
    if (m_settings_ptr->route() != Settings::RouteDirect || !QHostAddress(m_host).isNull())
    {
        m_addresses = { m_host };
        connectNext();

        return;
    }

    if (m_host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0)
    {
        m_addresses = { QStringLiteral("127.0.0.1"), QStringLiteral("::1") };
        connectNext();

        return;
    }

    const int serial = m_serial;
    m_resolver_ptr->resolve(m_host, this, [this, serial](const QList<QHostAddress> &addresses, const QString &error)
    {
        if (serial != m_serial)
        {
            return;
        }

        if (addresses.isEmpty())
        {
            fail(tr("The address of %1 could not be found: %2").arg(m_host, error));

            return;
        }

        m_addresses.clear();

        for (const QHostAddress &address : addresses)
        {
            m_addresses.append(address.toString());
        }

        connectNext();
    });
}

void MailConnection::connectNext()
{
    const QString address = m_addresses.takeFirst();
    QSslSocket *socket_ptr = new QSslSocket(this);
    m_socket_ptr = socket_ptr;

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(m_settings_ptr->strictTls13() ? QSsl::TlsV1_3OrLater : QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    // Session tickets would allow a server to recognize a returning client
    ssl.setSslOption(QSsl::SslOptionDisableSessionTickets, true);
    ssl.setSslOption(QSsl::SslOptionDisableSessionPersistence, true);
    socket_ptr->setSslConfiguration(ssl);
    socket_ptr->setProxy(m_settings_ptr->proxy());
    socket_ptr->setPeerVerifyName(m_host);

    connect(socket_ptr, &QSslSocket::encrypted, this, [this]()
    {
        m_timeout.stop();
        emit ready();
    });
    connect(socket_ptr, &QSslSocket::connected, this, [this]()
    {
        if (m_startTls)
        {
            m_timeout.stop();
            emit ready();
        }
    });
    connect(socket_ptr, &QSslSocket::readyRead, this, &MailConnection::received);
    connect(socket_ptr, &QSslSocket::errorOccurred, this, [this, socket_ptr](QAbstractSocket::SocketError error)
    {
        const bool unreachable = error == QAbstractSocket::ConnectionRefusedError || error == QAbstractSocket::NetworkError
            || error == QAbstractSocket::SocketTimeoutError;

        // Another address of the same server may work, e.g. IPv4 when IPv6 does not
        if (unreachable && !m_addresses.isEmpty() && m_timeout.isActive())
        {
            socket_ptr->disconnect(this);
            socket_ptr->deleteLater();
            connectNext();

            return;
        }

        const QList<QSslError> sslErrors = socket_ptr->sslHandshakeErrors();
        QString text = socket_ptr->errorString();

        if (!sslErrors.isEmpty())
        {
            text = tr("The certificate of %1 is not valid: %2").arg(m_host, sslErrors.constFirst().errorString());
        }
        else if (error == QAbstractSocket::RemoteHostClosedError)
        {
            text = tr("%1 closed the connection.").arg(m_host);
        }

        fail(text);
    });

    if (m_startTls)
    {
        socket_ptr->connectToHost(address, static_cast<quint16>(m_port));
    }
    else
    {
        socket_ptr->connectToHostEncrypted(address, static_cast<quint16>(m_port), m_host);
    }
}

void MailConnection::startTls()
{
    if (m_socket_ptr == nullptr)
    {
        return;
    }

    if (m_socket_ptr->bytesAvailable() > 0)
    {
        fail(tr("%1 sent unexpected data before the encryption started.").arg(m_host));

        return;
    }

    m_startTls = false;
    m_timeout.start();
    m_socket_ptr->startClientEncryption();
}

void MailConnection::close()
{
    ++m_serial;
    m_timeout.stop();
    m_addresses.clear();

    if (m_socket_ptr != nullptr)
    {
        QSslSocket *socket_ptr = m_socket_ptr;
        m_socket_ptr = nullptr;
        socket_ptr->disconnect(this);
        // Sends what is still buffered (LOGOUT, QUIT) and goes away by itself
        connect(socket_ptr, &QAbstractSocket::disconnected, socket_ptr, &QObject::deleteLater);
        socket_ptr->disconnectFromHost();

        if (socket_ptr->state() == QAbstractSocket::UnconnectedState)
        {
            socket_ptr->deleteLater();
        }
    }
}

void MailConnection::send(const QByteArray &data)
{
    if (m_socket_ptr != nullptr)
    {
        m_socket_ptr->write(data);
    }
}

QByteArray MailConnection::receive()
{
    return m_socket_ptr == nullptr ? QByteArray() : m_socket_ptr->readAll();
}

bool MailConnection::isEncrypted() const
{
    return m_socket_ptr != nullptr && m_socket_ptr->isEncrypted();
}

QVariantMap MailConnection::securityInfo() const
{
    QVariantMap result;

    if (!isEncrypted())
    {
        return result;
    }

    const QSslCipher cipher = m_socket_ptr->sessionCipher();
    QString protocol = cipher.protocolString();

    if (m_socket_ptr->sessionProtocol() == QSsl::TlsV1_3)
    {
        protocol = QStringLiteral("TLS 1.3");
    }
    else if (m_socket_ptr->sessionProtocol() == QSsl::TlsV1_2)
    {
        protocol = QStringLiteral("TLS 1.2");
    }

    QVariantList chain;
    const QList<QSslCertificate> certificates = m_socket_ptr->peerCertificateChain();

    for (const QSslCertificate &certificate : certificates)
    {
        chain.append(describe(certificate));
    }

    // Some TLS back ends report the server certificate only
    if (chain.isEmpty() && !m_socket_ptr->peerCertificate().isNull())
    {
        chain.append(describe(m_socket_ptr->peerCertificate()));
    }

    result[QStringLiteral("host")] = m_host;
    result[QStringLiteral("protocol")] = protocol;
    result[QStringLiteral("cipher")] = cipher.name();
    result[QStringLiteral("chain")] = chain;

    return result;
}

void MailConnection::fail(const QString &error)
{
    close();
    emit failed(error);
}
