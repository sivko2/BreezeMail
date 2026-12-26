#pragma once

#include "DohResolver.h"
#include "Settings.h"

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrlQuery>

class QTcpServer;
class QTcpSocket;

// Result of signing in at Microsoft
struct SignInResult
{
    // Opens the mailbox for about an hour
    QString accessToken;
    // Gets new access tokens; may be empty
    QString refreshToken;
    // Seconds until the access token expires
    int seconds = 0;
    // Error text, empty on success
    QString error;
    // Microsoft refused: the user has to sign in again
    bool refused = false;
};

// Signs in to a Microsoft account (OAuth 2.0 authorization code flow with PKCE, RFC 7636 and
// RFC 8252). The user signs in with the normal browser, so BreezeMail never sees the password.
// The browser hands the answer to a port of this computer that is open only while waiting.
// One object does one sign-in; the owner deletes it after finished().
class MicrosoftSignIn : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates the object.
     *
     * Parameters:
     * - settings_ptr: Route and TLS version.
     * - resolver_ptr: DNS over HTTPS.
     * - parent_ptr: Owning QObject.
     */
    MicrosoftSignIn(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);

    ~MicrosoftSignIn() override;

    /*
     * Returns: True when BreezeMail was built with a client ID of Microsoft (see README.md).
     */
    static bool isAvailable();

    /*
     * Opens the browser and waits for the user.
     *
     * Parameters:
     * - email: Mail address proposed on the sign-in page.
     */
    void openBrowser(const QString &email);

    /*
     * Gets a new access token without the user.
     *
     * Parameters:
     * - refreshToken: Refresh token.
     */
    void refresh(const QString &refreshToken);

signals:
    // The sign-in ended
    void finished(const SignInResult &result);

private:
    /*
     * Reads a request of the browser.
     *
     * Parameters:
     * - socket_ptr: Connection of the browser.
     */
    void readBrowser(QTcpSocket *socket_ptr);

    /*
     * Answers the browser and closes the connection.
     *
     * Parameters:
     * - socket_ptr: Connection of the browser.
     * - status: HTTP status, e.g. "200 OK".
     * - text: Text shown to the user.
     */
    static void answerBrowser(QTcpSocket *socket_ptr, const QByteArray &status, const QString &text);

    /*
     * Asks Microsoft for tokens.
     *
     * Parameters:
     * - form: Fields of the request without client ID and scope.
     */
    void requestToken(QUrlQuery form);

    /*
     * Sends the request for tokens.
     *
     * Parameters:
     * - body: Encoded fields.
     * - address: Resolved address of the server, empty to connect by name.
     */
    void post(const QByteArray &body, const QString &address);

    /*
     * Ends the sign-in once.
     *
     * Parameters:
     * - result: Result.
     */
    void finish(const SignInResult &result);

    // Route and TLS version
    Settings *m_settings_ptr;
    // DNS over HTTPS
    DohResolver *m_resolver_ptr;
    // HTTPS client, without cache and cookies on disk
    QNetworkAccessManager m_network;
    // Waits for the browser, null when it is not needed
    QTcpServer *m_server_ptr;
    // Limits the time for the user
    QTimer m_timeout;
    // Address the browser returns to
    QString m_redirect;
    // Random value that has to come back from the browser
    QString m_state;
    // PKCE secret: a stolen code is worthless without it
    QString m_verifier;
    // finished() was emitted
    bool m_finished;
};
