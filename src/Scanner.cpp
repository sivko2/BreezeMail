#include "Scanner.h"

#include "MailEngine.h"
#include "SecureMemory.h"

#include <QBuffer>
#include <QImage>
#include <QThread>

// Longer side of the small pictures, in pixels
static const int PREVIEW_SIDE = 480;

#ifdef BREEZE_TEST
/*
 * Plays a scanner, so tests never move a real one.
 *
 * Parameters:
 * - job: Work and result.
 */
static void runTestDevice(ScanJob &job)
{
    if (job.deviceId.isEmpty())
    {
        job.devices = { { QStringLiteral("test"), QStringLiteral("Test scanner") } };
    }
    else if (job.source == ScanJob::Feeder)
    {
        job.error = QStringLiteral("There is no paper in the document feeder.");
    }
    else
    {
        QThread::msleep(300);
        QImage image(job.dpi * 827 / 100, job.dpi * 1169 / 100, QImage::Format_RGB32);
        image.fill(job.color ? QColor(255, 240, 200) : QColor(230, 230, 230));
        job.pages.append(ScanDocument::page(image, job.dpi));
    }
}
#endif

Scanner::Scanner(MailEngine *mail_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_mail_ptr(mail_ptr)
    , m_refreshing(false)
{
    // "Burn" leaves no page behind
    connect(mail_ptr, &MailEngine::forgetRequested, this, [this](const QString &account)
    {
        if (account.isEmpty())
        {
            discard();
        }
    });
    refresh();
}

Scanner::~Scanner()
{
    blockSignals(true);
    discard();
}

QThread *Scanner::start(const std::shared_ptr<ScanJob> &job_ptr, const std::function<void()> &done)
{
    QThread *thread_ptr = QThread::create([job_ptr]()
    {
#ifdef BREEZE_TEST
        if (!job_ptr->prepareOnly)
        {
            runTestDevice(*job_ptr);

            return;
        }
#endif

        ScannerDevice::run(*job_ptr);
    });
    // The thread has no owner: a scanner that hangs must not keep BreezeMail from exiting
    connect(thread_ptr, &QThread::finished, thread_ptr, &QObject::deleteLater);
    connect(thread_ptr, &QThread::finished, this, done);
    thread_ptr->start();

    return thread_ptr;
}

void Scanner::refresh()
{
    if (m_refreshing)
    {
        return;
    }

    m_refreshing = true;
    const auto job_ptr = std::make_shared<ScanJob>();
    start(job_ptr, [this, job_ptr]()
    {
        m_refreshing = false;
        m_devices = job_ptr->devices;
        emit devicesChanged();
    });
}

void Scanner::scan(int device, int source, bool color, int dpi)
{
    if (m_job_ptr || device < 0 || device >= m_devices.size())
    {
        return;
    }

    m_job_ptr = std::make_shared<ScanJob>();
    m_job_ptr->deviceId = m_devices.at(device).id;
    m_job_ptr->source = source;
    m_job_ptr->color = color;
    m_job_ptr->dpi = dpi;
    m_error.clear();
    emit scanningChanged();

    const std::shared_ptr<ScanJob> job_ptr = m_job_ptr;
    start(job_ptr, [this, job_ptr]()
    {
        // The scan was given up meanwhile
        if (m_job_ptr != job_ptr)
        {
            return;
        }

        for (const ScanPage &page : std::as_const(job_ptr->pages))
        {
            QByteArray small;
            QBuffer buffer(&small);
            buffer.open(QIODevice::WriteOnly);
            QImage::fromData(page.jpeg).scaled(PREVIEW_SIDE, PREVIEW_SIDE, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(&buffer, "PNG");
            m_previews.append(m_mail_ptr->images()->add(small));
            m_pages.append(page);
        }

        // Pages before a paper jam are kept
        m_error = job_ptr->error;
        m_job_ptr.reset();
        emit pagesChanged();
        emit scanningChanged();
    });
}

void Scanner::removePage(int index)
{
    if (index < 0 || index >= m_pages.size())
    {
        return;
    }

    SecureMemory::wipe(m_pages[index].jpeg);
    m_mail_ptr->images()->remove(m_previews.at(index));
    m_pages.removeAt(index);
    m_previews.removeAt(index);
    emit pagesChanged();
}

QVariantMap Scanner::attach(const QString &name)
{
    const QVariantMap result = m_mail_ptr->attachData(name, QStringLiteral("application/pdf"), ScanDocument::toPdf(m_pages));

    // Too large: the user can remove pages
    if (!result.contains(QStringLiteral("error")))
    {
        discard();
    }

    return result;
}

void Scanner::discard()
{
    if (m_job_ptr)
    {
        m_job_ptr->cancelled = true;
        m_job_ptr.reset();
    }

    while (!m_pages.isEmpty())
    {
        removePage(static_cast<int>(m_pages.size()) - 1);
    }

    m_error.clear();
    emit scanningChanged();
}

bool Scanner::available() const
{
    return !m_devices.isEmpty();
}

QStringList Scanner::deviceNames() const
{
    QStringList names;

    for (const ScannerInfo &device : m_devices)
    {
        names.append(device.name);
    }

    return names;
}

bool Scanner::scanning() const
{
    return m_job_ptr != nullptr;
}

QStringList Scanner::previews() const
{
    return m_previews;
}

QString Scanner::error() const
{
    return m_error;
}
