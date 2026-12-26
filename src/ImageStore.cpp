#include "ImageStore.h"

#include "SecureMemory.h"

#include <QBuffer>
#include <QImageReader>
#include <QMutexLocker>
#include <QNetworkRequest>

// Address of the provider
static const char *const ADDRESS_PREFIX = "image://mail/";
// Largest picture, in pixels (protects against tiny files that unpack to gigabytes)
static const qint64 MAX_PIXELS = 40LL * 1000 * 1000;

// Network access manager that never reaches the network
class NoNetworkManager : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    /*
     * Answers with empty data.
     *
     * Parameters:
     * - operation: Unused.
     * - request: Unused.
     * - data_ptr: Unused.
     *
     * Returns: Empty reply.
     */
    QNetworkReply *createRequest(Operation operation, const QNetworkRequest &request, QIODevice *data_ptr) override
    {
        Q_UNUSED(operation)
        Q_UNUSED(request)
        Q_UNUSED(data_ptr)

        return QNetworkAccessManager::createRequest(GetOperation, QNetworkRequest(QUrl(QStringLiteral("data:,"))), nullptr);
    }
};

QString ImageStore::add(const QByteArray &data)
{
    QByteArray bytes = data;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    const QByteArray format = QImageReader::imageFormat(&buffer);

    // Vector formats could refer to other files
    if (format != "png" && format != "jpeg" && format != "jpg" && format != "gif" && format != "webp")
    {
        return QString();
    }

    QImageReader reader(&buffer, format);
    reader.setAutoDetectImageFormat(false);
    reader.setAutoTransform(true);
    const QSize size = reader.size();

    if (!size.isValid() || static_cast<qint64>(size.width()) * size.height() > MAX_PIXELS)
    {
        return QString();
    }

    const QImage image = reader.read();

    if (image.isNull())
    {
        return QString();
    }

    const QString id = SecureMemory::randomToken(16);
    QMutexLocker locker(&m_mutex);
    m_images.insert(id, image);

    return QString::fromLatin1(ADDRESS_PREFIX) + id;
}

void ImageStore::remove(const QString &address)
{
    QMutexLocker locker(&m_mutex);
    m_images.remove(address.mid(static_cast<qsizetype>(qstrlen(ADDRESS_PREFIX))));
}

QImage ImageStore::find(const QString &id) const
{
    QMutexLocker locker(&m_mutex);

    return m_images.value(id);
}

MailImageProvider::MailImageProvider(const std::shared_ptr<ImageStore> &store_ptr)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_store_ptr(store_ptr)
{
}

QImage MailImageProvider::requestImage(const QString &id, QSize *size_ptr, const QSize &requestedSize)
{
    QImage image = m_store_ptr->find(id);

    if (image.isNull())
    {
        // A null picture would print a warning for every closed mail
        image = QImage(1, 1, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
    }

    if (size_ptr != nullptr)
    {
        *size_ptr = image.size();
    }

    if (requestedSize.width() > 0 && requestedSize.height() > 0)
    {
        return image.scaled(requestedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    return image;
}

QNetworkAccessManager *NoNetworkFactory::create(QObject *parent_ptr)
{
    return new NoNetworkManager(parent_ptr);
}
