#pragma once

#include "ScannerDevice.h"

#include <QObject>
#include <QStringList>
#include <QVariantMap>

#include <functional>
#include <memory>

class MailEngine;
class QThread;

// Scanner for the user interface: knows whether the computer has one, collects scanned pages
// in memory and attaches them to a mail as PDF document.
class Scanner : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY devicesChanged)
    Q_PROPERTY(QStringList deviceNames READ deviceNames NOTIFY devicesChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QStringList previews READ previews NOTIFY pagesChanged)
    Q_PROPERTY(QString error READ error NOTIFY scanningChanged)

public:
    /*
     * Creates the scanner and looks for devices.
     *
     * Parameters:
     * - mail_ptr: Mail engine that keeps the attachments.
     * - parent_ptr: Owning QObject.
     */
    explicit Scanner(MailEngine *mail_ptr, QObject *parent_ptr = nullptr);

    /*
     * Stops a scan and forgets the pages.
     */
    ~Scanner() override;

    /*
     * Looks for scanners again, in the background.
     */
    Q_INVOKABLE void refresh();

    /*
     * Scans; the pages are added to those scanned before.
     *
     * Parameters:
     * - device: Position in deviceNames.
     * - source: Where the paper is (see ScanJob::Source).
     * - color: True for colours, false for shades of gray.
     * - dpi: Resolution in dots per inch.
     */
    Q_INVOKABLE void scan(int device, int source, bool color, int dpi);

    /*
     * Removes a scanned page.
     *
     * Parameters:
     * - index: Position of the page.
     */
    Q_INVOKABLE void removePage(int index);

    /*
     * Turns the pages into an attachment and forgets them.
     *
     * Parameters:
     * - name: File name.
     *
     * Returns: Token, name and size of the attachment, or an error.
     */
    Q_INVOKABLE QVariantMap attach(const QString &name);

    /*
     * Stops a scan and forgets all pages.
     */
    Q_INVOKABLE void discard();

    /*
     * Returns: True when the computer has a scanner.
     */
    bool available() const;

    /*
     * Returns: Names of the scanners.
     */
    QStringList deviceNames() const;

    /*
     * Returns: True while a page is scanned.
     */
    bool scanning() const;

    /*
     * Returns: Small pictures (image:// addresses) of the pages.
     */
    QStringList previews() const;

    /*
     * Returns: Why the last scan failed, empty on success.
     */
    QString error() const;

signals:
    // Scanners were found or are gone
    void devicesChanged();
    // A scan began or ended
    void scanningChanged();
    // Pages were added or removed
    void pagesChanged();

private:
    /*
     * Runs a job in its own thread.
     *
     * Parameters:
     * - job_ptr: Work.
     * - done: Called in the thread of this object afterwards.
     *
     * Returns: Thread; it deletes itself.
     */
    QThread *start(const std::shared_ptr<ScanJob> &job_ptr, const std::function<void()> &done);

    // Mail engine
    MailEngine *m_mail_ptr;
    // Scanners
    QList<ScannerInfo> m_devices;
    // Scanners are being looked for
    bool m_refreshing;
    // Running scan or null
    std::shared_ptr<ScanJob> m_job_ptr;
    // Scanned pages
    QList<ScanPage> m_pages;
    // Small pictures of the pages
    QStringList m_previews;
    // Error of the last scan
    QString m_error;
};
