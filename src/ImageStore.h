#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QNetworkAccessManager>
#include <QQmlNetworkAccessManagerFactory>
#include <QQuickImageProvider>

#include <memory>

// Pictures of the mails that are open, in memory only. A mail refers to them with random
// names, so it cannot reach pictures of another mail.
class ImageStore
{
public:
    /*
     * Decodes and keeps a picture. Only PNG, JPEG, GIF and WebP are accepted.
     *
     * Parameters:
     * - data: Encoded picture.
     *
     * Returns: image:// address, empty when it cannot be shown.
     */
    QString add(const QByteArray &data);

    /*
     * Forgets a picture.
     *
     * Parameters:
     * - address: image:// address.
     */
    void remove(const QString &address);

    /*
     * Finds a picture. Called from any thread.
     *
     * Parameters:
     * - id: Name of the picture.
     *
     * Returns: Picture, null when it does not exist.
     */
    QImage find(const QString &id) const;

private:
    // Protects the pictures
    mutable QMutex m_mutex;
    // Pictures by name
    QHash<QString, QImage> m_images;
};

// Gives the pictures of the store to QML as image://mail/<name>
class MailImageProvider : public QQuickImageProvider
{
public:
    /*
     * Creates the provider.
     *
     * Parameters:
     * - store_ptr: Pictures.
     */
    explicit MailImageProvider(const std::shared_ptr<ImageStore> &store_ptr);

    /*
     * Finds a picture.
     *
     * Parameters:
     * - id: Name of the picture.
     * - size_ptr: Receives the original size.
     * - requestedSize: Wanted size, may be invalid.
     *
     * Returns: Picture.
     */
    QImage requestImage(const QString &id, QSize *size_ptr, const QSize &requestedSize) override;

private:
    // Pictures
    std::shared_ptr<ImageStore> m_store_ptr;
};

// Second line of defence: the user interface itself has no network. Should an address ever
// get past the sanitizer, nothing is requested.
class NoNetworkFactory : public QQmlNetworkAccessManagerFactory
{
public:
    /*
     * Creates a network access manager that answers every request with nothing.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     *
     * Returns: Manager.
     */
    QNetworkAccessManager *create(QObject *parent_ptr) override;
};
