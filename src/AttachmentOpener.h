#pragma once

#include "Mime.h"

#include <QObject>
#include <QStringList>
#include <QTimer>

// Opens attachments with the programs of Windows, after the user agreed. Other programs can
// only read files, so a temporary copy is written to %LOCALAPPDATA%\BreezeMail\opened. All
// copies are deleted when BreezeMail exits or burns everything, and at the next start if a
// program still held them.
class AttachmentOpener : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates the opener and deletes copies left from the last time.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit AttachmentOpener(QObject *parent_ptr = nullptr);

    /*
     * Opens an attachment. The type is checked again here (see Mime::isViewable).
     *
     * Parameters:
     * - attachment: Attachment.
     *
     * Returns: Error text, empty on success.
     */
    QString open(const MailAttachment &attachment);

    /*
     * Deletes all copies. Those a program still holds are tried again until they are gone.
     */
    void clean();

    /*
     * Returns: Folder of the copies.
     */
    static QString folder();

private:
    /*
     * Deletes the copies in m_old.
     */
    void removeOld();

    // Folders of copies that are not wanted any more
    QStringList m_old;
    // Tries to delete them again
    QTimer m_retry;
};
