#pragma once

#include "Settings.h"

#include <QList>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Mail account
struct MailAccount
{
    // How a connection is encrypted; there is no unencrypted choice
    enum Security
    {
        Tls = 0,       // Encrypted from the first byte
        StartTls = 1   // Starts in the clear and must be switched to TLS before anything is sent
    };

    // Random identifier
    QString id;
    // Name shown to recipients
    QString name;
    // Mail address
    QString email;
    // User name for both servers
    QString userName;
    // Password, or the refresh token of a browser sign-in; empty when the user wants to be asked
    QString password;
    // True when the password is kept (encrypted)
    bool savePassword = false;
    // Text below new mails
    QString signature;
    // Server for reading
    QString imapHost;
    // Port of the server for reading
    int imapPort = 993;
    // Encryption of the server for reading
    int imapSecurity = Tls;
    // Server for sending
    QString smtpHost;
    // Port of the server for sending
    int smtpPort = 465;
    // Encryption of the server for sending
    int smtpSecurity = Tls;

    /*
     * Returns: Values for the account dialog, without the password.
     */
    QVariantMap toMap() const;
};

// Keeps the accounts in the registry, encrypted with Windows DPAPI
class AccountStore
{
public:
    /*
     * Loads the accounts.
     *
     * Parameters:
     * - settings_ptr: Encrypted storage.
     */
    explicit AccountStore(Settings *settings_ptr);

    /*
     * Returns: Accounts in their order.
     */
    const QList<MailAccount> &accounts() const;

    /*
     * Finds an account.
     *
     * Parameters:
     * - id: Identifier.
     *
     * Returns: Account, with an empty identifier when it does not exist.
     */
    MailAccount find(const QString &id) const;

    /*
     * Adds an account, or replaces the one with the same identifier.
     *
     * Parameters:
     * - account: Account.
     *
     * Returns: False when it could not be stored.
     */
    bool save(const MailAccount &account);

    /*
     * Removes an account.
     *
     * Parameters:
     * - id: Identifier.
     */
    void remove(const QString &id);

    /*
     * Returns: Mail providers to choose from, each with "id" and "name".
     */
    static QVariantList providers();

    /*
     * Proposes the server settings for an address. The list is built in: nobody is asked.
     *
     * Parameters:
     * - email: Mail address (may be empty when a provider is given).
     * - providerId: Provider the user chose, used when the domain of the address is unknown (may be empty).
     *
     * Returns: Server settings and, for a known provider, "provider" (its identifier), "note" with what the user has
     *          to do, "page" where to do it, "appPassword", "webSignIn" and "unsupported". Empty when nothing is known.
     */
    static QVariantMap suggest(const QString &email, const QString &providerId = QString());

    /*
     * Tells why accounts on a server cannot be used.
     *
     * Parameters:
     * - imapHost: Server for reading.
     *
     * Returns: Explanation, empty when nothing is known to prevent it.
     */
    static QString obstacle(const QString &imapHost);

    /*
     * Tells whether the accounts on a server are opened with a sign-in in the browser instead of a password.
     *
     * Parameters:
     * - imapHost: Server for reading.
     *
     * Returns: True for Microsoft's server.
     */
    static bool usesWebSignIn(const QString &imapHost);

    /*
     * Removes the spaces that providers show in app passwords to make them readable. Other passwords stay as they are.
     *
     * Parameters:
     * - imapHost: Server for reading.
     * - password: Typed password.
     *
     * Returns: Password to use.
     */
    static QString cleanPassword(const QString &imapHost, const QString &password);

private:
    /*
     * Writes the accounts.
     *
     * Returns: False on failure.
     */
    bool write();

    // Encrypted storage
    Settings *m_settings_ptr;
    // Accounts
    QList<MailAccount> m_accounts;
};
