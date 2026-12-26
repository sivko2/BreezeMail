#pragma once

#include "AccountStore.h"
#include "MailConnection.h"

#include <QObject>
#include <QQueue>
#include <QTimer>

#include <functional>

// Sends one mail (RFC 5321) and then deletes itself. The own computer is never named: the
// greeting uses a neutral address.
class SmtpClient : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates a client for one mail.
     *
     * Parameters:
     * - settings_ptr: Route and TLS version.
     * - resolver_ptr: DNS over HTTPS.
     * - parent_ptr: Owning QObject.
     */
    SmtpClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);

    /*
     * Sends a mail; finished() tells the result.
     *
     * Parameters:
     * - account: Account with password.
     * - recipients: Checked addresses of all recipients.
     * - raw: Mail with CRLF line ends.
     */
    void send(const MailAccount &account, const QStringList &recipients, const QByteArray &raw);

signals:
    // The mail was accepted, or nothing was sent
    void finished(bool ok, const QString &error);

private:
    // Handles a complete answer: code and text of all lines
    using ReplyHandler = std::function<void(int code, const QByteArray &text)>;

    /*
     * Reads complete answers.
     */
    void readReplies();

    /*
     * Sends a line.
     *
     * Parameters:
     * - line: Command without line end.
     * - handler: Receives the answer.
     */
    void command(const QByteArray &line, const ReplyHandler &handler);

    /*
     * Introduces the client; continues with STARTTLS or signing in.
     */
    void greet();

    /*
     * Signs in.
     *
     * Parameters:
     * - offers: Answer to the introduction.
     */
    void signIn(const QByteArray &offers);

    /*
     * Names the sender, the recipients one by one, then sends the mail.
     */
    void sendEnvelope();

    /*
     * Names the next recipient, or sends the mail after the last one.
     */
    void sendRecipient();

    /*
     * Ends the transfer.
     *
     * Parameters:
     * - error: Error text, empty on success.
     */
    void finish(const QString &error);

    // Connection to the server
    MailConnection m_connection;
    // Account with password
    MailAccount m_account;
    // Recipients not named yet
    QStringList m_recipients;
    // Mail
    QByteArray m_raw;
    // Received data
    QByteArray m_buffer;
    // Lines of an incomplete answer
    QByteArray m_reply;
    // Handler of the next answer
    ReplyHandler m_handler;
    // Greeting was received
    bool m_greeted;
    // Result was announced
    bool m_finished;
    // Ends the transfer when the server does not answer
    QTimer m_timeout;
};
