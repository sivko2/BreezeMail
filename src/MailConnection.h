#pragma once

#include "DohResolver.h"
#include "Settings.h"

#include <QHostAddress>
#include <QObject>
#include <QSslSocket>
#include <QTimer>
#include <QVariantMap>

// Encrypted connection to a mail server, used by the IMAP and SMTP clients. Host names are
// resolved over HTTPS (direct route) or by the SOCKS5 proxy (Tor), certificates are always
// checked and there is no way to go on after a certificate error.
class MailConnection : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates an unconnected connection.
     *
     * Parameters:
     * - settings_ptr: Route and TLS version.
     * - resolver_ptr: DNS over HTTPS.
     * - parent_ptr: Owning QObject.
     */
    MailConnection(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);

    /*
     * Connects to a server.
     *
     * Parameters:
     * - host: Host name.
     * - port: TCP port.
     * - startTls: True when the connection starts unencrypted and startTls() follows.
     */
    void open(const QString &host, int port, bool startTls);

    /*
     * Switches an unencrypted connection to TLS. Fails when the server has already sent more:
     * that text could come from somebody in between.
     */
    void startTls();

    /*
     * Closes the connection without announcing it.
     */
    void close();

    /*
     * Sends data. Nothing but the greeting and STARTTLS is ever sent unencrypted.
     *
     * Parameters:
     * - data: Data.
     */
    void send(const QByteArray &data);

    /*
     * Returns: Everything received since the last call.
     */
    QByteArray receive();

    /*
     * Returns: True when the connection is encrypted.
     */
    bool isEncrypted() const;

    /*
     * Returns: Protocol, cipher and certificate chain for the certificate dialog.
     */
    QVariantMap securityInfo() const;

signals:
    // The connection can be used (encrypted, or unencrypted when STARTTLS follows)
    void ready();
    // Data arrived
    void received();
    // The connection failed or ended
    void failed(const QString &error);

private:
    /*
     * Connects to the next address of the server.
     */
    void connectNext();

    /*
     * Closes the connection and announces the error once.
     *
     * Parameters:
     * - error: Error text.
     */
    void fail(const QString &error);

    // Route and TLS version
    Settings *m_settings_ptr;
    // DNS over HTTPS
    DohResolver *m_resolver_ptr;
    // Current socket, null while closed
    QSslSocket *m_socket_ptr;
    // Limits the time for connecting
    QTimer m_timeout;
    // Host name, also the expected name in the certificate
    QString m_host;
    // TCP port
    int m_port;
    // Connection starts unencrypted
    bool m_startTls;
    // Addresses not tried yet
    QStringList m_addresses;
    // Raised by every open and close, so late answers of the resolver are ignored
    int m_serial;
};
