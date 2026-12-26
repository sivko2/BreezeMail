#pragma once

#include "Mime.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariantList>

class MailEngine;
class ImageLoader;

// One open mail for QML. The mail lives in memory as long as this object does.
class MessageView : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString subject READ subject NOTIFY changed)
    Q_PROPERTY(QString from READ from NOTIFY changed)
    Q_PROPERTY(QString fromEmail READ fromEmail NOTIFY changed)
    Q_PROPERTY(QString fromName READ fromName NOTIFY changed)
    Q_PROPERTY(QString to READ to NOTIFY changed)
    Q_PROPERTY(QString cc READ cc NOTIFY changed)
    Q_PROPERTY(QString date READ date NOTIFY changed)
    Q_PROPERTY(bool isHtml READ isHtml NOTIFY changed)
    Q_PROPERTY(QString html READ html NOTIFY changed)
    Q_PROPERTY(QVariantList attachments READ attachments NOTIFY changed)
    Q_PROPERTY(int blockedImages READ blockedImages NOTIFY changed)
    Q_PROPERTY(int trackers READ trackers NOTIFY changed)
    Q_PROPERTY(bool loadingImages READ loadingImages NOTIFY changed)
    Q_PROPERTY(bool flagged READ flagged NOTIFY flaggedChanged)

public:
    /*
     * Creates an empty view.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit MessageView(QObject *parent_ptr = nullptr);

    /*
     * Forgets the mail and its pictures.
     */
    ~MessageView() override;

    /*
     * Loads a mail and marks it as read.
     *
     * Parameters:
     * - account: Account identifier.
     * - folder: Folder.
     * - uid: Mail.
     */
    Q_INVOKABLE void load(const QString &account, const QString &folder, quint32 uid);

    /*
     * Forgets the mail.
     */
    Q_INVOKABLE void clear();

    /*
     * Loads the remote pictures of this mail once.
     */
    Q_INVOKABLE void loadImages();

    /*
     * Always loads the remote pictures of this sender: the sender becomes a trusted contact.
     */
    Q_INVOKABLE void trustSender();

    /*
     * Saves an attachment. Windows is told that the file comes from the internet.
     *
     * Parameters:
     * - index: Position in the list of attachments.
     * - target: File chosen by the user.
     *
     * Returns: Error text, empty on success.
     */
    Q_INVOKABLE QString saveAttachment(int index, const QUrl &target) const;

    /*
     * Opens an attachment with the program Windows uses for its type, after the user agreed.
     *
     * Parameters:
     * - index: Position in the list of attachments.
     *
     * Returns: Error text, empty on success.
     */
    Q_INVOKABLE QString openAttachment(int index) const;

    /*
     * Prepares an answer.
     *
     * Parameters:
     * - mode: "reply", "replyAll", "forward" or "forwardOriginal" (like a new mail).
     *
     * Returns: Values for the compose pane.
     */
    Q_INVOKABLE QVariantMap answer(const QString &mode) const;

    /*
     * Returns: True while the mail is loaded.
     */
    bool loading() const;

    /*
     * Returns: True when a mail is shown.
     */
    bool loaded() const;

    /*
     * Returns: Error text, empty when there is none.
     */
    QString error() const;

    /*
     * Returns: Subject.
     */
    QString subject() const;

    /*
     * Returns: Sender with name and address.
     */
    QString from() const;

    /*
     * Returns: Address of the sender.
     */
    QString fromEmail() const;

    /*
     * Returns: Name of the sender, or the address.
     */
    QString fromName() const;

    /*
     * Returns: Recipients.
     */
    QString to() const;

    /*
     * Returns: Recipients of copies.
     */
    QString cc() const;

    /*
     * Returns: Date and time.
     */
    QString date() const;

    /*
     * Returns: True when the mail has formatted text.
     */
    bool isHtml() const;

    /*
     * Returns: Safe HTML.
     */
    QString html() const;

    /*
     * Returns: Attachments with name, size and whether they can be opened.
     */
    QVariantList attachments() const;

    /*
     * Returns: Number of remote pictures that were not loaded.
     */
    int blockedImages() const;

    /*
     * Returns: Number of trackers that were removed.
     */
    int trackers() const;

    /*
     * Returns: True while remote pictures are loaded.
     */
    bool loadingImages() const;

    /*
     * Returns: True when the mail is flagged.
     */
    bool flagged() const;

signals:
    // Anything changed
    void changed();
    // The mail was flagged, or its flag was removed
    void flaggedChanged();

private:
    /*
     * Builds the safe HTML with the pictures known so far.
     */
    void render();

    /*
     * Remembers whether the mail is flagged.
     *
     * Parameters:
     * - on: True when it is flagged.
     */
    void setFlagged(bool on);

    /*
     * Returns: Attachments shown to the user.
     */
    QList<MailAttachment> visibleAttachments() const;

    // Mail
    MailMessage m_message;
    // Account identifier
    QString m_account;
    // Folder
    QString m_folder;
    // Identifier in the folder
    quint32 m_uid;
    // Raised by every load, so late answers are ignored
    int m_serial;
    // Mail is being loaded
    bool m_loading;
    // Mail is shown
    bool m_loaded;
    // Mail is flagged
    bool m_flagged;
    // Error text
    QString m_error;
    // Safe HTML
    QString m_html;
    // Remote pictures that were not loaded
    QStringList m_remoteImages;
    // Number of trackers that were removed
    int m_trackers;
    // Pictures (image:// addresses) by their address in the mail
    QHash<QString, QString> m_images;
    // Running loader of remote pictures
    QPointer<ImageLoader> m_loader_ptr;
};
