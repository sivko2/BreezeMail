#include "ModelStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocale>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>

#ifdef BREEZE_TEST
// Local copy of Hugging Face
static const char *const SERVER = "https://localhost:21443/";
static const char *const FOLDER = "/BreezeMailTest/models";
#else
static const char *const SERVER = "https://huggingface.co/";
// Below the local application data (installer/BreezeMail.iss removes it)
static const char *const FOLDER = "/BreezeMail/models";
#endif

// Model file of older versions, which BreezeMail does not use any more
static const char *const OLD_FILE = "Qwen3.5-2B-Q4_K_M.gguf";
// Ending of a file that is not complete
static const char *const PART = ".part";
// Longest silence of the server, in milliseconds
static const int TIMEOUT_MS = 60000;
// Largest number of redirects
static const int MAX_REDIRECTS = 5;
// Data waiting in memory, in bytes
static const qint64 BUFFER = 8 * 1024 * 1024;
// Space that stays free on the disk, in bytes
static const qint64 SPARE_SPACE = 1024LL * 1024 * 1024;

/*
 * Returns: Models the user can choose. The first one is the default.
 */
static const QList<ModelInfo> &catalog()
{
    static const QList<ModelInfo> models
    {
        { QStringLiteral("qwen"), QStringLiteral("Qwen 3.5 2B"),
          QStringLiteral("unsloth/Qwen3.5-2B-GGUF/resolve/f6d5376be1edb4d416d56da11e5397a961aca8ae/"),
          QStringLiteral("Qwen3.5-2B-Q8_0.gguf"), 2012012800,
          "1b04acba824817554f4ce23639bc8495ff70453b8fcb047900c731521021f2c1", 2300000000, LocalModel::Qwen },
        { QStringLiteral("gemma"), QStringLiteral("Gemma 4 E4B"),
          QStringLiteral("google/gemma-4-E4B-it-qat-q4_0-gguf/resolve/4b4a2c1d584be7264f87aac328a1bc739ce81b6c/"),
          QStringLiteral("gemma-4-E4B_q4_0-it.gguf"), 5154941280,
          "676c35070db6dbe52f93e9c864ee0fba4eddea94b9c875d9cb10daff453fbaee", 5600000000, LocalModel::Gemma },
        { QStringLiteral("ministral"), QStringLiteral("Ministral 3 3B"),
          QStringLiteral("mistralai/Ministral-3-3B-Instruct-2512-GGUF/resolve/eb599d408350ea2bb60452cb86be7c7b2fc28227/"),
          QStringLiteral("Ministral-3-3B-Instruct-2512-Q8_0.gguf"), 3652204704,
          "8c2b72eb5861304fcfd5e82f1eddd6efa4115737f4239fd216a028a8852413ef", 4300000000, LocalModel::Mistral },
        { QStringLiteral("eurollm"), QStringLiteral("EuroLLM 1.7B"),
          QStringLiteral("mradermacher/EuroLLM-1.7B-Instruct-GGUF/resolve/1aa52b74d3ae149da5c6885d4693dea0fa572489/"),
          QStringLiteral("EuroLLM-1.7B-Instruct.Q8_0.gguf"), 1763775712,
          "2a8567f5247eb288dd7cd19efe541fa1c34f9a689ba7ed2974264499255b73f0", 2100000000, LocalModel::ChatMl },
        { QStringLiteral("granite"), QStringLiteral("Granite 4.2 3B"),
          QStringLiteral("ibm-granite/granite-4.2-3b-GGUF/resolve/c40945d71cd90f249a56985e8155551a9188dc30/"),
          QStringLiteral("granite-4.2-3b-Q8_0.gguf"), 3892651552,
          "fbe986738041418e26de9e123ba740cb654931f85bf572a71bd01f9e6b85e53d", 4200000000, LocalModel::Granite }
    };

    return models;
}

/*
 * Checks where a download may go.
 *
 * Parameters:
 * - url: Address.
 *
 * Returns: True for Hugging Face and its download servers.
 */
static bool isAllowed(const QUrl &url)
{
    const QString host = url.host().toLower();
#ifdef BREEZE_TEST
    const bool known = host == QLatin1String("localhost");
#else
    const bool known = (host == QLatin1String("huggingface.co") || host.endsWith(QLatin1String(".huggingface.co"))
                        || host.endsWith(QLatin1String(".hf.co"))) && url.port(443) == 443;
#endif

    return url.scheme() == QLatin1String("https") && known && url.userInfo().isEmpty();
}

/*
 * Formats a size for the user.
 *
 * Parameters:
 * - bytes: Size.
 *
 * Returns: Text in GB.
 */
static QString gigabytes(qint64 bytes)
{
    return QStringLiteral("%1 GB").arg(QLocale().toString(bytes / 1e9, 'f', 1));
}

ModelStore::ModelStore(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_settings_ptr(settings_ptr)
    , m_resolver_ptr(resolver_ptr)
    , m_downloading(false)
    , m_checking(false)
    , m_serial(0)
    , m_announced(-1)
    , m_failed(false)
{
    // Nobody could delete it in the settings
    const QString old = QFileInfo(path()).path() + QLatin1Char('/') + QLatin1String(OLD_FILE);
    QFile::remove(old);
    QFile::remove(old + QLatin1String(PART));
    // The download goes on over the new route
    connect(settings_ptr, &Settings::routeChanged, this, [this]()
    {
        m_network.clearConnectionCache();

        if (m_downloading && !m_checking)
        {
            cancel();
            download();
        }
    });
}

ModelStore::~ModelStore()
{
    blockSignals(true);
    cancel();
}

bool ModelStore::supported() const
{
    static const bool result = LocalModel::supported();

    return result;
}

QStringList ModelStore::names() const
{
    QStringList result;

    for (const ModelInfo &model : catalog())
    {
        result.append(tr("%1 (download %2, memory %3)").arg(model.name, gigabytes(model.size), gigabytes(model.memory)));
    }

    return result;
}

int ModelStore::current() const
{
    const QString id = m_settings_ptr->labelModel(Settings::LabelLocal);

    for (int i = 0; i < catalog().size(); ++i)
    {
        if (catalog().at(i).id == id)
        {
            return i;
        }
    }

    return 0;
}

void ModelStore::setCurrent(int index)
{
    // A running download belongs to the chosen model
    if (index < 0 || index >= catalog().size() || index == current() || m_downloading)
    {
        return;
    }

    m_settings_ptr->setLabelModel(Settings::LabelLocal, catalog().at(index).id);
    m_status.clear();
    m_failed = false;
    emit changed();
    emit modelChanged();
}

const ModelInfo &ModelStore::info() const
{
    return catalog().at(current());
}

QString ModelStore::path() const
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String(FOLDER) + QLatin1Char('/') + info().file;
}

bool ModelStore::installed() const
{
    return QFileInfo(path()).size() == info().size;
}

bool ModelStore::partial() const
{
    return QFileInfo::exists(path() + QLatin1String(PART));
}

bool ModelStore::downloading() const
{
    return m_downloading;
}

bool ModelStore::checking() const
{
    return m_checking;
}

double ModelStore::progress() const
{
    const qint64 size = m_file.isOpen() ? m_file.size() : QFileInfo(path() + QLatin1String(PART)).size();

    return qBound(0.0, static_cast<double>(size) / static_cast<double>(info().size), 1.0);
}

QString ModelStore::status() const
{
    return m_status;
}

bool ModelStore::failed() const
{
    return m_failed;
}

void ModelStore::download()
{
    if (m_downloading || installed() || !supported())
    {
        return;
    }

    ++m_serial;
    m_downloading = true;
    m_checking = false;
    m_failed = false;
    m_announced = -1;
    m_status.clear();
    m_writeError.clear();
    const QString folder = QFileInfo(path()).path();
    m_file.setFileName(path() + QLatin1String(PART));

    if (!QDir().mkpath(folder) || !m_file.open(QIODevice::ReadWrite))
    {
        finish(tr("The file cannot be written: %1").arg(m_file.errorString()));

        return;
    }

    if (m_file.size() > info().size)
    {
        m_file.resize(0);
    }

    if (QStorageInfo(folder).bytesAvailable() < info().size - m_file.size() + SPARE_SPACE)
    {
        finish(tr("There is not enough free space on the disk."));

        return;
    }

    m_file.seek(m_file.size());
    emit changed();

    if (m_file.size() == info().size)
    {
        verify();

        return;
    }

    request(QUrl(QString::fromLatin1(SERVER) + info().address + info().file), 0);
}

void ModelStore::cancel()
{
    if (m_downloading)
    {
        finish(QString());
    }
}

void ModelStore::remove()
{
    cancel();
    emit releaseRequested();
    QFile::remove(path() + QLatin1String(PART));
    m_failed = QFile::exists(path()) && !QFile::remove(path());
    m_status = m_failed ? tr("The file could not be deleted.") : QString();
    emit changed();
    emit modelChanged();
}

void ModelStore::request(const QUrl &url, int redirects)
{
    if (!isAllowed(url))
    {
        finish(tr("The download was sent to an unknown server and was stopped."));

        return;
    }

    // A proxy resolves the name itself; "localhost" is this computer
    if (m_settings_ptr->route() != Settings::RouteDirect || url.host() == QLatin1String("localhost"))
    {
        get(url, QString(), redirects);

        return;
    }

    const int serial = m_serial;
    m_resolver_ptr->resolve(url.host(), this, [this, serial, url, redirects](const QList<QHostAddress> &addresses, const QString &error)
    {
        if (serial != m_serial)
        {
            return;
        }

        if (addresses.isEmpty())
        {
            finish(tr("The address of %1 could not be found: %2").arg(url.host(), error));

            return;
        }

        get(url, addresses.constFirst().toString(), redirects);
    });
}

void ModelStore::get(const QUrl &url, const QString &address, int redirects)
{
    QUrl target = url;
    QNetworkRequest request;

    // The connection goes to the resolved address; certificate and request name the host
    if (!address.isEmpty())
    {
        request.setPeerVerifyName(url.host());
        request.setRawHeader("Host", url.host().toLatin1());
        target.setHost(address);
    }

    request.setUrl(target);
    request.setRawHeader("User-Agent", "Mozilla/5.0");
    request.setRawHeader("Accept", "*/*");
    request.setRawHeader("Accept-Language", "en");
    // The size and checksum are those of the file itself
    request.setRawHeader("Accept-Encoding", "identity");

    if (m_file.size() > 0)
    {
        request.setRawHeader("Range", "bytes=" + QByteArray::number(m_file.size()) + '-');
    }

    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(TIMEOUT_MS);

    QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
    ssl.setProtocol(m_settings_ptr->strictTls13() ? QSsl::TlsV1_3OrLater : QSsl::TlsV1_2OrLater);
    ssl.setPeerVerifyMode(QSslSocket::VerifyPeer);
    request.setSslConfiguration(ssl);

    m_network.setProxy(m_settings_ptr->proxy());
    QNetworkReply *reply_ptr = m_network.get(request);
    reply_ptr->setReadBufferSize(BUFFER);
    m_reply_ptr = reply_ptr;
    const int serial = m_serial;
    connect(reply_ptr, &QNetworkReply::readyRead, this, [this, reply_ptr, serial]()
    {
        if (serial == m_serial)
        {
            write(reply_ptr);
        }
    });
    connect(reply_ptr, &QNetworkReply::finished, this, [this, reply_ptr, serial, url, redirects]()
    {
        reply_ptr->deleteLater();

        if (serial != m_serial)
        {
            return;
        }

        const int status = reply_ptr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray location = reply_ptr->rawHeader("Location");

        if (status >= 301 && status <= 308 && !location.isEmpty() && redirects < MAX_REDIRECTS)
        {
            this->request(url.resolved(QUrl::fromEncoded(location)), redirects + 1);

            return;
        }

        write(reply_ptr);

        if (!m_writeError.isEmpty())
        {
            finish(m_writeError);
        }
        else if (m_file.size() == info().size)
        {
            verify();
        }
        else
        {
            finish(tr("The download stopped: %1. Press Continue to go on.")
                       .arg(reply_ptr->error() == QNetworkReply::NoError ? tr("the server sent too little") : reply_ptr->errorString()));
        }
    });
}

void ModelStore::write(QNetworkReply *reply_ptr)
{
    const int status = reply_ptr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if ((status != 200 && status != 206) || !m_writeError.isEmpty())
    {
        reply_ptr->readAll();

        return;
    }

    // Checked once, before the first byte of this answer is written
    if (!reply_ptr->property("started").toBool())
    {
        reply_ptr->setProperty("started", true);
        const QByteArray start = "bytes " + QByteArray::number(m_file.size()) + '-';

        if (status == 200)
        {
            // The server starts from the beginning
            m_file.resize(0);
            m_file.seek(0);
        }
        else if (!reply_ptr->rawHeader("Content-Range").startsWith(start))
        {
            m_writeError = tr("The server sent another part of the file.");
            reply_ptr->abort();

            return;
        }
    }

    const QByteArray data = reply_ptr->readAll();

    if (m_file.size() + data.size() > info().size)
    {
        m_file.resize(0);
        m_writeError = tr("The file is not the expected one and was deleted.");
        reply_ptr->abort();

        return;
    }

    if (m_file.write(data) != data.size() || !m_file.flush())
    {
        m_writeError = tr("The file cannot be written: %1").arg(m_file.errorString());
        reply_ptr->abort();

        return;
    }

    const int thousandths = static_cast<int>(progress() * 1000);

    if (thousandths != m_announced)
    {
        m_announced = thousandths;
        emit changed();
    }
}

void ModelStore::verify()
{
    m_file.close();
    m_checking = true;
    m_status = tr("Checking the file...");
    emit changed();

    const int serial = m_serial;
    m_stop_ptr = std::make_shared<std::atomic_bool>(false);
    auto good_ptr = std::make_shared<std::atomic_bool>(false);
    QThread *thread_ptr = QThread::create([stop_ptr = m_stop_ptr, good_ptr, name = m_file.fileName(), expected = info().hash]()
    {
        QFile file(name);
        QCryptographicHash hash(QCryptographicHash::Sha256);

        if (!file.open(QIODevice::ReadOnly))
        {
            return;
        }

        while (!file.atEnd() && !*stop_ptr)
        {
            const QByteArray data = file.read(BUFFER);

            if (data.isEmpty())
            {
                return;
            }

            hash.addData(data);
        }

        *good_ptr = !*stop_ptr && hash.result().toHex() == expected;
    });
    connect(thread_ptr, &QThread::finished, thread_ptr, &QObject::deleteLater);
    connect(thread_ptr, &QThread::finished, this, [this, serial, good_ptr]()
    {
        if (serial != m_serial)
        {
            return;
        }

        if (!*good_ptr)
        {
            QFile::remove(m_file.fileName());
            finish(tr("The file is not the expected one and was deleted."));
        }
        else if (!QFile::rename(m_file.fileName(), path()))
        {
            finish(tr("The file cannot be written: %1").arg(path()));
        }
        else
        {
            finish(QString());
            emit modelChanged();
        }
    });
    thread_ptr->start(QThread::LowPriority);
}

void ModelStore::finish(const QString &error)
{
    ++m_serial;
    m_downloading = false;
    m_checking = false;
    m_failed = !error.isEmpty();
    m_status = error;

    if (m_stop_ptr)
    {
        *m_stop_ptr = true;
    }

    if (m_reply_ptr)
    {
        m_reply_ptr->abort();
    }

    m_file.close();
    emit changed();
}
