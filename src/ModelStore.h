#pragma once

#include "DohResolver.h"
#include "LocalModel.h"
#include "Settings.h"

#include <QFile>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <atomic>
#include <memory>

// Language model that can be downloaded
struct ModelInfo
{
    // Short name in the settings, the same for all sizes of a model
    QString id;
    // Name for the user
    QString name;
    // Repository and fixed revision at Hugging Face
    QString address;
    // File name
    QString file;
    // Size of the file in bytes
    qint64 size = 0;
    // SHA-256 of the file, hexadecimal
    QByteArray hash;
    // Memory the model needs, in bytes
    qint64 memory = 0;
    // Prompt format
    LocalModel::Format format = LocalModel::Qwen;
    // Smallest graphics card it is for, in GB of its memory; 0 for all computers
    int card = 0;
};

// Downloads language models from Hugging Face when the user asks for it, and keeps them in
// %LOCALAPPDATA%\BreezeMail\models. Files, sizes and checksums are built in, so nobody can
// hand BreezeMail another file. The memory of the graphics card decides which size of a model is
// offered. Nothing about the user or their mails is sent.
class ModelStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY changed)
    Q_PROPERTY(bool installed READ installed NOTIFY changed)
    Q_PROPERTY(bool partial READ partial NOTIFY changed)
    Q_PROPERTY(bool removable READ removable NOTIFY changed)
    Q_PROPERTY(bool downloading READ downloading NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
    /*
     * Creates the store.
     *
     * Parameters:
     * - settings_ptr: Chosen model, route and TLS version.
     * - resolver_ptr: Resolver for the direct route.
     * - parent_ptr: Owning QObject.
     */
    ModelStore(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);
    ~ModelStore() override;

    /*
     * Returns: True when this computer can run the models.
     */
    bool supported() const;

    /*
     * Returns: Names of the models for this computer with their sizes, for the user.
     */
    QStringList names() const;

    /*
     * Returns: Position of the chosen model.
     */
    int current() const;

    /*
     * Chooses a model.
     *
     * Parameters:
     * - index: Position.
     */
    void setCurrent(int index);

    /*
     * Returns: The chosen model.
     */
    const ModelInfo &info() const;

    /*
     * Returns: File of the chosen model.
     */
    QString path() const;

    /*
     * Returns: True when the chosen model is downloaded.
     */
    bool installed() const;

    /*
     * Returns: True when a part of the chosen model is downloaded.
     */
    bool partial() const;

    /*
     * Returns: True when there is anything of the chosen model to delete, also in the size for another graphics card.
     */
    bool removable() const;

    /*
     * Returns: True while a model is downloaded or checked.
     */
    bool downloading() const;

    /*
     * Returns: True while the checksum is calculated.
     */
    bool checking() const;

    /*
     * Returns: Downloaded part of the chosen model, 0 to 1.
     */
    double progress() const;

    /*
     * Returns: Result of the last download, for the user.
     */
    QString status() const;

    /*
     * Returns: True when the status is an error.
     */
    bool failed() const;

    /*
     * Downloads the chosen model, or goes on with a part.
     */
    Q_INVOKABLE void download();

    /*
     * Stops the download. The downloaded part is kept.
     */
    Q_INVOKABLE void cancel();

    /*
     * Deletes the chosen model, or the downloaded part, in all sizes.
     */
    Q_INVOKABLE void remove();

signals:
    // Anything shown in the settings changed
    void changed();
    // The language of the names changed
    void namesChanged();
    // Another model is chosen, or the chosen one was downloaded or deleted
    void modelChanged();
    // The file of a model is about to be deleted: it must not be in use any more
    void releaseRequested();

private:
    /*
     * Resolves the host of an address and reads from it.
     *
     * Parameters:
     * - url: Address.
     * - redirects: Number of redirects so far.
     */
    void request(const QUrl &url, int redirects);

    /*
     * Reads from an address.
     *
     * Parameters:
     * - url: Address.
     * - address: Resolved address, empty when a proxy resolves the name.
     * - redirects: Number of redirects so far.
     */
    void get(const QUrl &url, const QString &address, int redirects);

    /*
     * Writes received data to the file.
     *
     * Parameters:
     * - reply_ptr: Reply.
     */
    void write(QNetworkReply *reply_ptr);

    /*
     * Compares the checksum of the complete file in the background.
     */
    void verify();

    /*
     * Ends the download.
     *
     * Parameters:
     * - error: Error text, empty on success or after "cancel".
     */
    void finish(const QString &error);

    // Settings
    Settings *m_settings_ptr;
    // Resolver
    DohResolver *m_resolver_ptr;
    // Connections
    QNetworkAccessManager m_network;
    // Running request
    QPointer<QNetworkReply> m_reply_ptr;
    // Downloaded part
    QFile m_file;
    // A download is running
    bool m_downloading;
    // The checksum is calculated
    bool m_checking;
    // Raised by every start and end, so late answers are ignored
    int m_serial;
    // Last progress that was announced, in thousandths
    int m_announced;
    // Error while writing
    QString m_writeError;
    // Text for the settings
    QString m_status;
    // The text is an error
    bool m_failed;
    // Tells the calculation of the checksum to give up
    std::shared_ptr<std::atomic_bool> m_stop_ptr;
};
