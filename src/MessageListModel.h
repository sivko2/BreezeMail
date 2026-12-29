#pragma once

#include "ImapClient.h"

#include <QAbstractListModel>

// Mails of the folder that is shown, newest first
class MessageListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    // Columns for QML
    enum Role
    {
        UidRole = Qt::UserRole + 1,   // Identifier in the folder
        PersonRole,                   // Sender, or recipients in the sent folder
        EmailRole,                    // Address of the sender
        SubjectRole,                  // Subject
        DateRole,                     // Short date
        SeenRole,                     // Mail was read
        FlaggedRole,                  // Mail is flagged
        AnsweredRole,                 // Mail was answered
        AttachmentsRole,              // Mail probably has attachments
        LabelRole,                    // Label of a language model (see LabelPrompt::Label)
        SureRole                      // How probable the label is, in percent; 0 when it is not known
    };

    /*
     * Creates an empty list.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit MessageListModel(QObject *parent_ptr = nullptr);

    /*
     * Returns: Number of mails.
     *
     * Parameters:
     * - parent: Unused, the model is a list.
     */
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;

    /*
     * Reads a value.
     *
     * Parameters:
     * - index: Mail.
     * - role: Column.
     *
     * Returns: Value.
     */
    QVariant data(const QModelIndex &index, int role) const override;

    /*
     * Returns: Column names for QML.
     */
    QHash<int, QByteArray> roleNames() const override;

    /*
     * Returns: Number of mails.
     */
    int count() const;

    /*
     * Replaces the mails. Rows that stay are kept, so the list does not jump.
     *
     * Parameters:
     * - headers: Mails, newest first.
     * - showRecipients: True to show the recipients instead of the sender.
     */
    void setHeaders(const QList<MailHeader> &headers, bool showRecipients);

    /*
     * Changes the marks of a mail.
     *
     * Parameters:
     * - uid: Mail.
     * - change: Changes the line.
     *
     * Returns: False when the mail is not in the list.
     */
    bool update(quint32 uid, const std::function<void(MailHeader &header)> &change);

    /*
     * Removes a mail from the list.
     *
     * Parameters:
     * - uid: Mail.
     */
    void remove(quint32 uid);

    /*
     * Shows the texts and dates again in the language of the user interface.
     */
    void retranslate();

    /*
     * Finds a mail.
     *
     * Parameters:
     * - uid: Mail.
     *
     * Returns: Position or -1.
     */
    Q_INVOKABLE int indexOf(quint32 uid) const;

    /*
     * Gives the values of a line to QML.
     *
     * Parameters:
     * - row: Position.
     *
     * Returns: Values by column name, empty when there is no such line.
     */
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    // Number of mails changed
    void countChanged();

private:
    // Mails
    QList<MailHeader> m_headers;
    // Recipients are shown instead of the sender
    bool m_showRecipients;
};
