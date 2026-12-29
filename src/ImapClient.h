#pragma once

#include "AccountStore.h"
#include "ImapParser.h"
#include "MailConnection.h"

#include <QObject>
#include <QQueue>
#include <QTimer>

#include <functional>

// Folder of an account
struct MailFolder
{
    // Purpose of a folder
    enum Role
    {
        Inbox,     // New mail
        Drafts,    // Drafts
        Sent,      // Sent mail
        Archive,   // Archive
        Junk,      // Unwanted mail
        Trash,     // Deleted mail
        Ordinary   // Any other folder
    };

    // Name as used in commands
    QByteArray path;
    // Name shown to the user (last part of the path)
    QString name;
    // Purpose
    Role role = Ordinary;
    // Nesting depth
    int depth = 0;
    // False for folders that only contain folders
    bool selectable = true;
    // Number of unread mails
    int unseen = 0;
};

// Line of the message list
struct MailHeader
{
    // Unique identifier in the folder
    quint32 uid = 0;
    // Sender, readable
    QString fromName;
    // Address of the sender
    QString fromEmail;
    // Recipients, readable (shown in the sent folder)
    QString to;
    // Subject
    QString subject;
    // Time the mail was sent
    QDateTime date;
    // Size in bytes
    qint64 size = 0;
    // Mail was read
    bool seen = false;
    // Mail is flagged
    bool flagged = false;
    // Mail was answered
    bool answered = false;
    // Mail was marked for deletion
    bool deleted = false;
    // Mail probably has attachments
    bool attachments = false;
    // Label of a language model (see LabelPrompt::Label), 0 when there is none
    int label = 0;
    // How probable the label is, in percent; 0 when it is not known
    int sure = 0;
};

// Reads the mails of one account (RFC 9051 and RFC 3501). Commands wait in a queue and are
// sent one at a time; commands for a folder select it first. Everything stays in memory.
class ImapClient : public QObject
{
    Q_OBJECT

public:
    // Called with the success of a command and the text of the server
    using DoneCallback = std::function<void(bool ok, const QString &message)>;

    /*
     * Creates an unconnected client.
     *
     * Parameters:
     * - settings_ptr: Route and TLS version.
     * - resolver_ptr: DNS over HTTPS.
     * - parent_ptr: Owning QObject.
     */
    ImapClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);

    /*
     * Connects and signs in.
     *
     * Parameters:
     * - account: Account with password.
     */
    void open(const MailAccount &account);

    /*
     * Signs out and forgets everything.
     */
    void close();

    /*
     * Returns: True after signing in.
     */
    bool isReady() const;

    /*
     * Returns: Folders, read when signing in.
     */
    const QList<MailFolder> &folders() const;

    /*
     * Finds the folder for a purpose.
     *
     * Parameters:
     * - role: Purpose.
     *
     * Returns: Path, empty when there is none.
     */
    QByteArray folderFor(MailFolder::Role role) const;

    /*
     * Returns: Details of the encryption for the certificate dialog.
     */
    QVariantMap securityInfo() const;

    /*
     * Reads the newest mails of a folder.
     *
     * Parameters:
     * - folder: Folder.
     * - count: Number of mails.
     * - callback: Receives the mails (newest first) and the number of mails in the folder.
     */
    void fetchNewest(const QByteArray &folder, int count,
                     const std::function<void(bool ok, const QString &message, const QList<MailHeader> &headers, int total)> &callback);

    /*
     * Searches a folder on the server.
     *
     * Parameters:
     * - folder: Folder.
     * - text: Text to find anywhere in a mail.
     * - limit: Largest number of results.
     * - callback: Receives the mails (newest first) and the number of all results.
     */
    void search(const QByteArray &folder, const QString &text, int limit,
                const std::function<void(bool ok, const QString &message, const QList<MailHeader> &headers, int total)> &callback);

    /*
     * Reads a complete mail without marking it as read.
     *
     * Parameters:
     * - folder: Folder.
     * - uid: Mail.
     * - callback: Receives the mail.
     * - limit: Number of bytes to read from the beginning, 0 for all.
     */
    void fetchMessage(const QByteArray &folder, quint32 uid,
                      const std::function<void(bool ok, const QString &message, const QByteArray &raw)> &callback, qint64 limit = 0);

    /*
     * Sets or removes a flag of one or several mails.
     *
     * Parameters:
     * - folder: Folder.
     * - uids: Mails.
     * - flag: Flag, e.g. "\\Seen".
     * - on: True to set it.
     * - callback: Receives the result.
     */
    void setFlag(const QByteArray &folder, const QList<quint32> &uids, const QByteArray &flag, bool on, const DoneCallback &callback);

    /*
     * Moves a mail to another folder.
     *
     * Parameters:
     * - folder: Folder.
     * - uids: Mails.
     * - target: New folder.
     * - callback: Receives the result.
     */
    void move(const QByteArray &folder, const QList<quint32> &uids, const QByteArray &target, const DoneCallback &callback);

    /*
     * Deletes a mail for good.
     *
     * Parameters:
     * - folder: Folder.
     * - uids: Mails.
     * - callback: Receives the result.
     */
    void remove(const QByteArray &folder, const QList<quint32> &uids, const DoneCallback &callback);

    /*
     * Stores a mail in a folder and marks it as read.
     *
     * Parameters:
     * - folder: Folder.
     * - raw: Mail with CRLF line ends.
     * - callback: Receives the result.
     */
    void append(const QByteArray &folder, const QByteArray &raw, const DoneCallback &callback);

    /*
     * Asks for the number of unread mails.
     *
     * Parameters:
     * - folder: Folder.
     */
    void updateUnseen(const QByteArray &folder);

    /*
     * Looks for new mail in the inbox; newMail() announces it.
     */
    void checkInbox();

    /*
     * Changes the number of unread mails after a mail was read here.
     *
     * Parameters:
     * - folder: Folder.
     * - difference: Added to the number.
     */
    void adjustUnseen(const QByteArray &folder, int difference);

signals:
    // Signed in, the folders are known
    void ready();
    // The number of unread mails of a folder changed
    void foldersChanged();
    // The inbox has new mails
    void newMail();
    // The server reported more mails in the selected folder, without being asked
    void folderGrew(const QByteArray &folder);
    // The connection ended; signInFailed is true when the server refused the password
    void failed(const QString &error, bool signInFailed);

private:
    /*
     * Sets or removes a mark.
     *
     * Parameters:
     * - folder: Folder path.
     * - uids: Mails, written for a command.
     * - flag: IMAP flag.
     * - on: True to set it.
     * - callback: Receives the result (may be null).
     */
    void storeFlag(const QByteArray &folder, const QByteArray &uids, const QByteArray &flag, bool on, const DoneCallback &callback);

    // Command waiting to be sent or answered
    struct Command
    {
        // Pieces: after each one but the last the server has to ask for more
        QByteArrayList pieces;
        // Receives untagged responses
        std::function<void(const QList<ImapToken> &tokens)> untagged;
        // Called at the end
        DoneCallback done;
        // Selects a folder: its number of mails is no news
        bool selects = false;
    };

    /*
     * Queues a command.
     *
     * Parameters:
     * - pieces: Command without tag and final line end; literals are separate pieces.
     * - done: Called at the end.
     * - untagged: Receives untagged responses.
     * - selects: True for the selection of a folder.
     */
    void queue(const QByteArrayList &pieces, const DoneCallback &done,
               const std::function<void(const QList<ImapToken> &tokens)> &untagged = nullptr, bool selects = false);

    /*
     * Queues the selection of a folder unless it is selected already.
     *
     * Parameters:
     * - folder: Folder.
     * - again: True to select it in any case, which refreshes the number of mails.
     * - done: Called after a selection (not when the folder is selected already).
     */
    void select(const QByteArray &folder, bool again = false, const DoneCallback &done = nullptr);

    /*
     * Queues the reading of message list lines.
     *
     * Parameters:
     * - command: FETCH command up to the set of mails.
     * - callback: Receives the lines, newest first.
     */
    void fetchHeaders(const QByteArray &command, const std::function<void(bool ok, const QString &message, const QList<MailHeader> &headers)> &callback);

    /*
     * Sends the next command when the server is idle.
     */
    void sendNext();

    /*
     * Takes complete responses out of the receive buffer.
     */
    void readResponses();

    /*
     * Handles one response.
     *
     * Parameters:
     * - response: Response without line end.
     */
    void handleResponse(const QByteArray &response);

    /*
     * Continues after the greeting or after TLS was switched on.
     */
    void askCapabilities();

    /*
     * Signs in with the best method the server offers.
     */
    void signIn();

    /*
     * Reads the folders and their unread mails, then announces ready().
     */
    void readFolders();

    /*
     * Appends a text argument to a command, as quoted string or literal.
     *
     * Parameters:
     * - pieces: Command.
     * - text: Argument.
     */
    static void appendText(QByteArrayList &pieces, const QByteArray &text);

    /*
     * Ends the connection with an error.
     *
     * Parameters:
     * - error: Error text.
     * - signInFailed: True when the server refused the password.
     */
    void fail(const QString &error, bool signInFailed = false);

    // Connection to the server
    MailConnection m_connection;
    // Account being used
    MailAccount m_account;
    // Received data not handled yet
    QByteArray m_buffer;
    // Position in the buffer up to which literals were skipped
    qsizetype m_scan;
    // Capabilities in upper case
    QByteArrayList m_capabilities;
    // Commands waiting; the first one is running when m_running is true
    QQueue<Command> m_queue;
    // A command was sent and not answered yet
    bool m_running;
    // Greeting of the server was received
    bool m_greeted;
    // Signed in and folders known
    bool m_ready;
    // The connection is just being ended: errors of the waiting commands do not count
    bool m_failing;
    // Raised by every connection, so callbacks of an old one do nothing
    int m_serial;
    // Number of the last tag
    int m_tag;
    // Folder that is selected once the queue is done
    QByteArray m_selected;
    // Number of mails in the selected folder
    int m_exists;
    // Folder that is selected at the server now; m_selected already counts the waiting commands
    QByteArray m_open;
    // Next identifier of the inbox, tells whether there is new mail
    quint32 m_inboxNext;
    // Folders
    QList<MailFolder> m_folders;
    // Ends the connection when a command is not answered
    QTimer m_timeout;
};
