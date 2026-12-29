#pragma once

#include "AccountStore.h"
#include "AttachmentOpener.h"
#include "ContactStore.h"
#include "DohResolver.h"
#include "ImageLoader.h"
#include "ImageStore.h"
#include "ImapClient.h"
#include "MessageListModel.h"
#include "MicrosoftSignIn.h"
#include "Mime.h"
#include "RequestFilter.h"
#include "Settings.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <memory>

// Heart of BreezeMail: signs in to the accounts, shows folders and mails, sends mail and
// looks for new mail. The user interface talks only to this class.
class MailEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int unread READ unread NOTIFY sidebarChanged)
    Q_PROPERTY(QVariantList sidebar READ sidebar NOTIFY sidebarChanged)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountsChanged)
    Q_PROPERTY(MessageListModel *messages READ messages CONSTANT)
    Q_PROPERTY(QString currentAccount READ currentAccount NOTIFY folderChanged)
    Q_PROPERTY(QString currentFolder READ currentFolder NOTIFY folderChanged)
    Q_PROPERTY(QString currentName READ currentName NOTIFY folderChanged)
    Q_PROPERTY(int currentRole READ currentRole NOTIFY folderChanged)
    Q_PROPERTY(QString searchText READ searchText NOTIFY folderChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY listStateChanged)
    Q_PROPERTY(int total READ total NOTIFY listStateChanged)
    Q_PROPERTY(QString listError READ listError NOTIFY listStateChanged)
    Q_PROPERTY(bool online READ online NOTIFY sidebarChanged)

public:
    // State of an account
    enum State
    {
        SignedOut = 0,    // Not connected, e.g. after "Burn" or without password
        Connecting = 1,   // Connecting or signing in
        Online = 2,       // Signed in
        Failed = 3        // Connection failed; it is tried again with the next check for new mail
    };
    Q_ENUM(State)

    /*
     * Creates the engine.
     *
     * Parameters:
     * - settings_ptr: Settings and encrypted storage.
     * - contacts_ptr: Address book.
     * - parent_ptr: Owning QObject.
     */
    MailEngine(Settings *settings_ptr, ContactStore *contacts_ptr, QObject *parent_ptr = nullptr);

    /*
     * Signs out of all accounts.
     */
    ~MailEngine() override;

    /*
     * Returns: The only engine.
     */
    static MailEngine *instance();

    /*
     * Signs in to all accounts; missing passwords are asked for.
     */
    Q_INVOKABLE void start();

    /*
     * Signs out everywhere and wipes mails, pictures and passwords that are not saved.
     */
    Q_INVOKABLE void burn();

    /*
     * Gives the values of an account to the account dialog.
     *
     * Parameters:
     * - id: Account identifier.
     *
     * Returns: Values without the password; empty when the account does not exist.
     */
    Q_INVOKABLE QVariantMap accountDetails(const QString &id) const;

    /*
     * Tells whether an account is opened with a sign-in in the browser.
     *
     * Parameters:
     * - id: Account identifier.
     *
     * Returns: True for Microsoft accounts.
     */
    Q_INVOKABLE bool usesWebSignIn(const QString &id) const;

    /*
     * Opens the browser to sign in to an account.
     *
     * Parameters:
     * - id: Account identifier.
     * - save: True to stay signed in after BreezeMail exits (encrypted).
     */
    Q_INVOKABLE void signInOnWeb(const QString &id, bool save);

    /*
     * Returns: Number of unread mails in the inboxes of all accounts that are signed in.
     */
    int unread() const;

    /*
     * Returns: Mail providers to choose from (see AccountStore::providers).
     */
    Q_INVOKABLE QVariantList mailProviders() const;

    /*
     * Proposes server settings.
     *
     * Parameters:
     * - email: Mail address.
     * - providerId: Provider the user chose (may be empty).
     *
     * Returns: Values for the account dialog (see AccountStore::suggest).
     */
    Q_INVOKABLE QVariantMap suggestServers(const QString &email, const QString &providerId = QString()) const;

    /*
     * Adds or changes an account and signs in.
     *
     * Parameters:
     * - values: Values of the account dialog; an empty password keeps the old one.
     *
     * Returns: Error text, empty on success.
     */
    Q_INVOKABLE QString saveAccount(const QVariantMap &values);

    /*
     * Removes an account from this computer. Mails on the server stay.
     *
     * Parameters:
     * - id: Account identifier.
     */
    Q_INVOKABLE void removeAccount(const QString &id);

    /*
     * Signs in to an account, asking for the password when it is not known.
     *
     * Parameters:
     * - id: Account identifier.
     */
    Q_INVOKABLE void connectAccount(const QString &id);

    /*
     * Signs in with a password the user typed.
     *
     * Parameters:
     * - id: Account identifier.
     * - password: Password.
     * - save: True to keep it (encrypted).
     */
    Q_INVOKABLE void providePassword(const QString &id, const QString &password, bool save);

    /*
     * Gives the details of the encrypted connection.
     *
     * Parameters:
     * - id: Account identifier.
     *
     * Returns: Values for the certificate dialog, empty when not connected.
     */
    Q_INVOKABLE QVariantMap securityInfo(const QString &id) const;

    /*
     * Shows a folder.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     */
    Q_INVOKABLE void selectFolder(const QString &account, const QString &folder);

    /*
     * Reads the shown folder again and looks for new mail in all accounts.
     */
    Q_INVOKABLE void refresh();

    /*
     * Shows more mails of the folder.
     */
    Q_INVOKABLE void loadMore();

    /*
     * Searches the shown folder.
     *
     * Parameters:
     * - text: Text to find, empty to show all mails again.
     */
    Q_INVOKABLE void search(const QString &text);

    /*
     * Marks a mail as read or unread.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     * - on: True for read.
     */
    Q_INVOKABLE void setSeen(const QString &account, const QString &folder, quint32 uid, bool on);

    /*
     * Marks several mails like setSeen().
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uids: Mails.
     * - on: True for read.
     */
    Q_INVOKABLE void setManySeen(const QString &account, const QString &folder, const QList<quint32> &uids, bool on);

    /*
     * Flags a mail for follow-up, or removes the flag.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     * - on: True to set it.
     */
    Q_INVOKABLE void setFlagged(const QString &account, const QString &folder, quint32 uid, bool on);

    /*
     * Flags several mails like setFlagged().
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uids: Mails.
     * - on: True to set the flag.
     */
    Q_INVOKABLE void setManyFlagged(const QString &account, const QString &folder, const QList<quint32> &uids, bool on);

    /*
     * Tells whether a mail of the shown list is flagged.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     * - fallback: Result for a mail that is not in the list.
     *
     * Returns: True when the mail is flagged.
     */
    bool isFlagged(const QString &account, const QString &folder, quint32 uid, bool fallback) const;

    /*
     * Tells whether deleting a mail in a folder is final.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     *
     * Returns: True when there is no trash or the folder is the trash.
     */
    Q_INVOKABLE bool deletesForGood(const QString &account, const QString &folder) const;

    /*
     * Moves a mail to the trash, or deletes it when it is there already.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     */
    Q_INVOKABLE void removeMessage(const QString &account, const QString &folder, quint32 uid);

    /*
     * Deletes several mails like removeMessage().
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder path.
     * - uids: Mails.
     */
    Q_INVOKABLE void removeMessages(const QString &account, const QString &folder, const QList<quint32> &uids);

    /*
     * Moves a mail.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     * - target: New folder.
     */
    Q_INVOKABLE void moveMessage(const QString &account, const QString &folder, quint32 uid, const QString &target);

    /*
     * Moves several mails like moveMessage().
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uids: Mails.
     * - target: New folder.
     */
    Q_INVOKABLE void moveMessages(const QString &account, const QString &folder, const QList<quint32> &uids, const QString &target);

    /*
     * Creates a folder. A refusal of the server is told with notice().
     *
     * Parameters:
     * - account: Account identifier.
     * - parent: Folder that will contain it, empty at the top.
     * - name: Readable name.
     *
     * Returns: Error text when the name cannot be used, otherwise empty.
     */
    Q_INVOKABLE QString createFolder(const QString &account, const QString &parent, const QString &name);

    /*
     * Renames a folder of the user. A refusal of the server is told with notice().
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder; those with a purpose, e.g. the inbox, are never renamed.
     * - name: New readable name.
     *
     * Returns: Error text when the name cannot be used, otherwise empty.
     */
    Q_INVOKABLE QString renameFolder(const QString &account, const QString &folder, const QString &name);

    /*
     * Deletes a folder of the user with its mails, unless it contains other folders.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder; those with a purpose, e.g. the inbox, are never deleted.
     */
    Q_INVOKABLE void deleteFolder(const QString &account, const QString &folder);

    /*
     * Finds the folder for a purpose.
     *
     * Parameters:
     * - account: Account identifier.
     * - role: MailFolder::Role value.
     *
     * Returns: Folder, empty when there is none.
     */
    Q_INVOKABLE QString folderFor(const QString &account, int role) const;

    /*
     * Lists the folders a mail can be moved to.
     *
     * Parameters:
     * - account: Account identifier.
     *
     * Returns: Folders with path, name and depth.
     */
    Q_INVOKABLE QVariantList foldersOf(const QString &account) const;

    /*
     * Reads a file that will be attached to a mail.
     *
     * Parameters:
     * - file: File chosen by the user.
     *
     * Returns: Token, name and size, or "error".
     */
    Q_INVOKABLE QVariantMap attachFile(const QUrl &file);

    /*
     * Attaches data that is not in a file, e.g. a scanned document.
     *
     * Parameters:
     * - name: File name for the recipient.
     * - mimeType: Type of the data.
     * - data: Data.
     *
     * Returns: Token, name and size, or an error.
     */
    QVariantMap attachData(const QString &name, const QString &mimeType, const QByteArray &data);

    /*
     * Forgets attachments of a mail that was sent or discarded.
     *
     * Parameters:
     * - tokens: Tokens of the attachments.
     */
    Q_INVOKABLE void releaseAttachments(const QStringList &tokens);

    /*
     * Returns: Opener of attachments of received mails.
     */
    AttachmentOpener *opener();

    /*
     * Sends a mail; sendFinished() tells the result.
     *
     * Parameters:
     * - token: Any text that identifies the mail in sendFinished().
     * - values: Values of the compose pane.
     *
     * Returns: Error text when the mail is not complete, otherwise empty.
     */
    Q_INVOKABLE QString send(const QString &token, const QVariantMap &values);

    /*
     * Checks a link of a mail.
     *
     * Parameters:
     * - link: Address.
     *
     * Returns: "url" to open (https or mailto), "host" for the question, empty when the link is refused.
     */
    Q_INVOKABLE QVariantMap checkLink(const QString &link) const;

    /*
     * Opens a checked https address in the browser of Windows.
     *
     * Parameters:
     * - link: Address.
     */
    Q_INVOKABLE void openLink(const QString &link) const;

    /*
     * Reads a mailto: address.
     *
     * Parameters:
     * - link: Address.
     *
     * Returns: Values for the compose pane.
     */
    Q_INVOKABLE QVariantMap parseMailto(const QString &link) const;

    /*
     * Copies text to the clipboard.
     *
     * Parameters:
     * - text: Text.
     */
    Q_INVOKABLE void copyText(const QString &text) const;

    /*
     * Returns: Accounts and their folders as a flat list for the sidebar.
     */
    QVariantList sidebar() const;

    /*
     * Returns: Accounts with id, email, name and signature.
     */
    QVariantList accounts() const;

    /*
     * Returns: Mails of the shown folder.
     */
    MessageListModel *messages();

    /*
     * Returns: Account of the shown folder.
     */
    QString currentAccount() const;

    /*
     * Returns: Shown folder.
     */
    QString currentFolder() const;

    /*
     * Returns: Readable name of the shown folder.
     */
    QString currentName() const;

    /*
     * Returns: Purpose of the shown folder (MailFolder::Role).
     */
    int currentRole() const;

    /*
     * Returns: Text that is searched, empty when all mails are shown.
     */
    QString searchText() const;

    /*
     * Returns: True while the list is read.
     */
    bool loading() const;

    /*
     * Returns: Number of mails in the folder or found by the search.
     */
    int total() const;

    /*
     * Returns: Why the list could not be read, empty when it could.
     */
    QString listError() const;

    /*
     * Returns: True when an account is connected.
     */
    bool online() const;

    /*
     * Reads a mail.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     * - callback: Receives the mail.
     * - limit: Number of bytes to read from the beginning, 0 for all.
     */
    void fetchMessage(const QString &account, const QString &folder, quint32 uid,
                      const std::function<void(bool ok, const QString &error, const QByteArray &raw)> &callback, qint64 limit = 0);

    /*
     * Keeps an attachment for a mail that is being written.
     *
     * Parameters:
     * - attachment: Attachment.
     *
     * Returns: Token, name and size.
     */
    QVariantMap keepAttachment(const MailAttachment &attachment);

    /*
     * Creates a loader for the pictures of one mail.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     *
     * Returns: Loader.
     */
    ImageLoader *createImageLoader(QObject *parent_ptr);

    /*
     * Returns: Mail address of an account.
     *
     * Parameters:
     * - id: Account identifier.
     */
    QString accountEmail(const QString &id) const;

    /*
     * Returns: Settings.
     */
    Settings *settings() const;

    /*
     * Returns: Resolver of the direct route.
     */
    DohResolver *resolver();

    /*
     * Returns: Address book.
     */
    ContactStore *contacts() const;

    /*
     * Returns: Pictures of open mails.
     */
    std::shared_ptr<ImageStore> images() const;

    /*
     * Returns: Hosts that are never contacted.
     */
    const RequestFilter &filter() const;

signals:
    // Accounts, their states or folders changed
    void sidebarChanged();
    // Accounts were added, changed or removed
    void accountsChanged();
    // Another folder or search is shown
    void folderChanged();
    // The state of the list changed
    void listStateChanged();
    // The password of an account, or a sign-in with the browser, is needed; error tells why the last one failed
    void passwordRequested(const QString &account, const QString &email, const QString &error);
    // A short message for the user
    void notice(const QString &text);
    // New mail arrived
    void newMail(const QString &account, const QString &email);
    // A mail was sent, or could not be sent
    void sendFinished(const QString &token, bool ok, const QString &error);
    // A mail was moved or deleted: views showing it have to close
    void messageGone(const QString &account, const QString &folder, quint32 uid);
    // A folder was renamed or deleted: views showing mails of it have to close
    void folderGone(const QString &account, const QString &folder);
    // A mail was flagged, or its flag was removed
    void flaggedChanged(const QString &account, const QString &folder, quint32 uid, bool on);
    // Views have to forget the mails of an account (of all accounts when it is empty)
    void forgetRequested(const QString &account);

private:
    // Callback with the account to sign in with, or an error text
    using AccessCallback = std::function<void(const MailAccount &account, const QString &error)>;

    // Connected account
    struct Session
    {
        // Account; the password is kept here for reconnecting and sending
        MailAccount account;
        // Client for reading, owned by the engine
        ImapClient *client_ptr = nullptr;
        // State
        State state = SignedOut;
        // Error text of the last failure
        QString error;
        // Access token of a browser sign-in
        QString accessToken;
        // When the access token expires
        QDateTime accessExpires;
        // Running sign-in or renewal of the access token
        QPointer<MicrosoftSignIn> signIn_ptr;
        // Work that waits for the access token
        QList<AccessCallback> waiting;
    };

    /*
     * Tells whether the access token of an account can still be used.
     *
     * Parameters:
     * - session: Session of the account.
     *
     * Returns: True when it is valid for some more minutes.
     */
    static bool hasAccess(const Session &session);

    /*
     * Gets what an account needs for signing in to its servers. For accounts with a password this is done at once;
     * for a browser sign-in the access token is renewed first when it is too old.
     *
     * Parameters:
     * - id: Account identifier.
     * - callback: Receives the account with the password or access token.
     */
    void withAccess(const QString &id, const AccessCallback &callback);

    /*
     * Takes over the result of a browser sign-in or renewal.
     *
     * Parameters:
     * - id: Account identifier.
     * - result: Result.
     * - byUser: True when the user signed in with the browser.
     */
    void finishSignIn(const QString &id, const SignInResult &result, bool byUser);

    /*
     * Stops a running browser sign-in or renewal and forgets the access token.
     *
     * Parameters:
     * - session_ptr: Session of the account.
     */
    void dropAccess(Session *session_ptr);

    /*
     * Creates the session of an account.
     *
     * Parameters:
     * - account: Account.
     */
    void addSession(const MailAccount &account);

    /*
     * Finds a connected client.
     *
     * Parameters:
     * - account: Account identifier.
     *
     * Returns: Client, null when the account is not signed in.
     */
    ImapClient *client(const QString &account) const;

    /*
     * Reads the shown folder or repeats the search.
     */
    void readList();

    /*
     * Shows the result of readList().
     *
     * Parameters:
     * - ok: True on success.
     * - message: Error text.
     * - headers: Mails.
     * - total: Number of all mails.
     */
    void showList(bool ok, const QString &message, const QList<MailHeader> &headers, int total);

    /*
     * Takes mails out of a folder.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder path.
     * - uids: Mails.
     * - target: Folder that receives them, empty to delete them for good.
     */
    void takeAway(const QString &account, const QString &folder, const QList<quint32> &uids, const QString &target);

    /*
     * Finds a folder the user may rename or delete.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder path.
     * - inside_ptr: Receives the paths of its subfolders.
     *
     * Returns: True when it exists and has no special purpose.
     */
    bool isOwnFolder(const QString &account, const QString &folder, QStringList *inside_ptr) const;

    /*
     * Announces changes of the sidebar soon; many changes become one.
     */
    void touchSidebar();

    /*
     * Returns: Callback that shows a notice when a command fails.
     */
    ImapClient::DoneCallback reportFailure();

    /*
     * Shows the flag of mails in the list and in open mails.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uids: Mails.
     * - on: True when they are flagged.
     */
    void showFlagged(const QString &account, const QString &folder, const QList<quint32> &uids, bool on);

    /*
     * Starts the timer for new mail with the time from the settings.
     */
    void updateTimer();

    // The only engine
    static MailEngine *s_instance_ptr;
    // Settings and encrypted storage
    Settings *m_settings_ptr;
    // Address book
    ContactStore *m_contacts_ptr;
    // Stored accounts
    AccountStore m_store;
    // Hosts that are never contacted
    RequestFilter m_filter;
    // DNS over HTTPS
    DohResolver m_resolver;
    // Pictures of open mails
    std::shared_ptr<ImageStore> m_images_ptr;
    // Sessions by account identifier
    QHash<QString, Session> m_sessions;
    // Mails of the shown folder
    MessageListModel m_messages;
    // Account of the shown folder
    QString m_account;
    // Shown folder
    QByteArray m_folder;
    // Text that is searched
    QString m_search;
    // Number of mails to show
    int m_limit;
    // Number of mails in the folder
    int m_total;
    // The list is being read
    bool m_loading;
    // Why the list could not be read
    QString m_listError;
    // Raised by every reading of the list, so late answers are ignored
    int m_listSerial;
    // Raised by every change of a mail; a list that was read before the change is out of date
    int m_changes;
    // Attachments of mails being written
    QHash<QString, MailAttachment> m_attachments;
    // Shows attachments with other programs
    AttachmentOpener m_opener;
    // Looks for new mail
    QTimer m_checkTimer;
    // Collects changes of the sidebar
    QTimer m_sidebarTimer;
    // Reconnects a moment after the route changed
    QTimer m_routeTimer;
};
