#include "ModelStore.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocale>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QThread>

#include <dxgi.h>
#include <wrl/client.h>

#ifdef BREEZE_TEST
// Local copy of Hugging Face
static const char *const SERVER = "https://localhost:21443/";
static const char *const FOLDER = "/BreezeMailTest/models";
#else
static const char *const SERVER = "https://huggingface.co/";
// Below the local application data (installer/BreezeMail.iss removes it)
static const char *const FOLDER = "/BreezeMail/models";
#endif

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
// Unit for the memory of graphics cards, in bytes
static const qint64 GIB = 1024LL * 1024 * 1024;
// Part of its nominal memory a graphics card has to report; the driver keeps some for itself
static const double CARD_SHARE = 0.95;

/*
 * Returns: All models. Those with the same id are sizes of one model, in ascending order of the graphics card they are for.
 */
static const QList<ModelInfo> &catalog()
{
    static const QList<ModelInfo> models
    {
        { QStringLiteral("qwen"), QStringLiteral("Qwen 3.5 2B"),
          QStringLiteral("unsloth/Qwen3.5-2B-GGUF/resolve/f6d5376be1edb4d416d56da11e5397a961aca8ae/"),
          QStringLiteral("Qwen3.5-2B-Q8_0.gguf"), 2012012800,
          "1b04acba824817554f4ce23639bc8495ff70453b8fcb047900c731521021f2c1", 2300000000, LocalModel::Qwen, 0 },
        { QStringLiteral("qwen"), QStringLiteral("Qwen 3.5 4B"),
          QStringLiteral("unsloth/Qwen3.5-4B-GGUF/resolve/e87f176479d0855a907a41277aca2f8ee7a09523/"),
          QStringLiteral("Qwen3.5-4B-Q6_K.gguf"), 3525956768,
          "fdedd781c9ce676ab66b018ca247ff78e8a33c98098a822c1e2d5075e7718f66", 4000000000, LocalModel::Qwen, 6 },
        { QStringLiteral("qwen"), QStringLiteral("Qwen 3.5 9B"),
          QStringLiteral("unsloth/Qwen3.5-9B-GGUF/resolve/3885219b6810b007914f3a7950a8d1b469d598a5/"),
          QStringLiteral("Qwen3.5-9B-Q4_K_M.gguf"), 5680522464,
          "03b74727a860a56338e042c4420bb3f04b2fec5734175f4cb9fa853daf52b7e8", 6200000000, LocalModel::Qwen, 8 },
        { QStringLiteral("qwen"), QStringLiteral("Qwen 3.5 9B"),
          QStringLiteral("unsloth/Qwen3.5-9B-GGUF/resolve/3885219b6810b007914f3a7950a8d1b469d598a5/"),
          QStringLiteral("Qwen3.5-9B-Q8_0.gguf"), 9527502048,
          "809626574d0cb43d4becfa56169980da2bb448f2299270f7be443cb89d0a6ae4", 10100000000, LocalModel::Qwen, 12 },
        // The 2B model compressed more, for all computers
        { QStringLiteral("qwen-q4"), QStringLiteral("Qwen 3.5 2B Q4"),
          QStringLiteral("unsloth/Qwen3.5-2B-GGUF/resolve/f6d5376be1edb4d416d56da11e5397a961aca8ae/"),
          QStringLiteral("Qwen3.5-2B-Q4_K_M.gguf"), 1280835840,
          "aaf42c8b7c3cab2bf3d69c355048d4a0ee9973d48f16c731c0520ee914699223", 2000000000, LocalModel::Qwen, 0 },
        { QStringLiteral("gemma"), QStringLiteral("Gemma 4 E4B"),
          QStringLiteral("google/gemma-4-E4B-it-qat-q4_0-gguf/resolve/4b4a2c1d584be7264f87aac328a1bc739ce81b6c/"),
          QStringLiteral("gemma-4-E4B_q4_0-it.gguf"), 5154941280,
          "676c35070db6dbe52f93e9c864ee0fba4eddea94b9c875d9cb10daff453fbaee", 5600000000, LocalModel::Gemma, 0 },
        { QStringLiteral("gemma"), QStringLiteral("Gemma 4 E4B"),
          QStringLiteral("unsloth/gemma-4-E4B-it-qat-GGUF/resolve/8c5a9e4fd5482e2be20fe0bf013b4c262a8f4265/"),
          QStringLiteral("gemma-4-E4B-it-qat-UD-Q4_K_XL.gguf"), 4215695776,
          "df0fd4ee07072c607c29a0a1cb4f98918426cca12f45a2776bdd6ee6d09a4de3", 4700000000, LocalModel::Gemma, 8 },
        { QStringLiteral("gemma"), QStringLiteral("Gemma 4 E4B"),
          QStringLiteral("unsloth/gemma-4-E4B-it-GGUF/resolve/bfc15c382204943c3a8fff0c750b94ae2364d7a3/"),
          QStringLiteral("gemma-4-E4B-it-Q8_0.gguf"), 8192953472,
          "f8854aa4480df62585a279e7ca0a881554fc18a41c59c4f62642d16a2ae47012", 8700000000, LocalModel::Gemma, 12 },
        { QStringLiteral("ministral"), QStringLiteral("Ministral 3 3B"),
          QStringLiteral("mistralai/Ministral-3-3B-Instruct-2512-GGUF/resolve/eb599d408350ea2bb60452cb86be7c7b2fc28227/"),
          QStringLiteral("Ministral-3-3B-Instruct-2512-Q8_0.gguf"), 3652204704,
          "8c2b72eb5861304fcfd5e82f1eddd6efa4115737f4239fd216a028a8852413ef", 4300000000, LocalModel::Mistral, 0 },
        { QStringLiteral("ministral"), QStringLiteral("Ministral 3 8B"),
          QStringLiteral("mistralai/Ministral-3-8B-Instruct-2512-GGUF/resolve/0102285ad796bd99af90f58de616092e5630e970/"),
          QStringLiteral("Ministral-3-8B-Instruct-2512-Q4_K_M.gguf"), 5198911904,
          "33e7a72cf5e6e2cfc2f2847075acc013d68bba023e35310cef86b5cf8fdca761", 6100000000, LocalModel::Mistral, 8 },
        { QStringLiteral("ministral"), QStringLiteral("Ministral 3 8B"),
          QStringLiteral("mistralai/Ministral-3-8B-Instruct-2512-GGUF/resolve/0102285ad796bd99af90f58de616092e5630e970/"),
          QStringLiteral("Ministral-3-8B-Instruct-2512-Q8_0.gguf"), 9029392800,
          "bd0ca58473b64618df4d08c1410cc25c910ca84e647833ebaf099e0fc0523b45", 9900000000, LocalModel::Mistral, 12 },
        { QStringLiteral("ministral"), QStringLiteral("Ministral 3 14B"),
          QStringLiteral("mistralai/Ministral-3-14B-Instruct-2512-GGUF/resolve/74fac473c43357d7fb2671713608183cc72496d0/"),
          QStringLiteral("Ministral-3-14B-Instruct-2512-Q8_0.gguf"), 14359836224,
          "8122acc8df446039d41dd9650dabb024d3c6b8dae6eff336d28ac2bddd3bbc13", 15400000000, LocalModel::Mistral, 16 },
        { QStringLiteral("eurollm"), QStringLiteral("EuroLLM 1.7B"),
          QStringLiteral("mradermacher/EuroLLM-1.7B-Instruct-GGUF/resolve/1aa52b74d3ae149da5c6885d4693dea0fa572489/"),
          QStringLiteral("EuroLLM-1.7B-Instruct.Q8_0.gguf"), 1763775712,
          "2a8567f5247eb288dd7cd19efe541fa1c34f9a689ba7ed2974264499255b73f0", 2100000000, LocalModel::ChatMl, 0 },
        { QStringLiteral("eurollm"), QStringLiteral("EuroLLM 9B"),
          QStringLiteral("bartowski/EuroLLM-9B-Instruct-GGUF/resolve/55e5590cc457e42ed197c34c5b10403472b05d54/"),
          QStringLiteral("EuroLLM-9B-Instruct-Q4_K_M.gguf"), 5582838496,
          "785a3b2883532381704ef74f866f822f179a931801d1ed1cf12e6deeb838806b", 6600000000, LocalModel::ChatMl, 8 },
        { QStringLiteral("eurollm"), QStringLiteral("EuroLLM 9B"),
          QStringLiteral("bartowski/EuroLLM-9B-Instruct-GGUF/resolve/55e5590cc457e42ed197c34c5b10403472b05d54/"),
          QStringLiteral("EuroLLM-9B-Instruct-Q8_0.gguf"), 9728449248,
          "5b6735847270c70eed9bb085856c3b4e5c6c74feff1e5fd270609ca8b83b85be", 10800000000, LocalModel::ChatMl, 12 },
        { QStringLiteral("granite"), QStringLiteral("Granite 4.2 3B"),
          QStringLiteral("ibm-granite/granite-4.2-3b-GGUF/resolve/c40945d71cd90f249a56985e8155551a9188dc30/"),
          QStringLiteral("granite-4.2-3b-Q8_0.gguf"), 3892651552,
          "fbe986738041418e26de9e123ba740cb654931f85bf572a71bd01f9e6b85e53d", 4200000000, LocalModel::Granite, 0 },
        { QStringLiteral("granite"), QStringLiteral("Granite 4.2 8B"),
          QStringLiteral("ibm-granite/granite-4.2-8b-GGUF/resolve/40810e10af3567962da08f06a982d795f4238bd5/"),
          QStringLiteral("granite-4.2-8b-Q8_0.gguf"), 9345613952,
          "fb66ad5750680c77c76b9dc095961375f14fc88ba15fd5fc084ef6e6701bad77", 10300000000, LocalModel::Granite, 12 }
    };

    return models;
}

/*
 * Reads the memory of the graphics cards. Windows is asked, so no driver has to start.
 *
 * Returns: Memory of the largest graphics card in bytes, 0 when there is none.
 */
static qint64 cardMemory()
{
#ifdef BREEZE_TEST
    // The same models on every computer that tests
    return qEnvironmentVariableIntValue("BREEZE_TEST_VRAM") * GIB;
#else
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory_ptr;
    qint64 result = 0;

    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory_ptr))))
    {
        return result;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter_ptr;

    for (UINT i = 0; SUCCEEDED(factory_ptr->EnumAdapters1(i, adapter_ptr.ReleaseAndGetAddressOf())); ++i)
    {
        DXGI_ADAPTER_DESC1 description = {};

        if (SUCCEEDED(adapter_ptr->GetDesc1(&description)) && (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0)
        {
            result = qMax(result, static_cast<qint64>(description.DedicatedVideoMemory));
        }
    }

    return result;
#endif
}

/*
 * Returns: Models the user can choose, each in the size for the graphics card of this computer. The first one is the default.
 */
static const QList<ModelInfo> &choices()
{
    static const QList<ModelInfo> models = []()
    {
        const qint64 memory = cardMemory();
        QList<ModelInfo> result;

        for (const ModelInfo &model : catalog())
        {
            if (static_cast<double>(memory) < static_cast<double>(model.card * GIB) * CARD_SHARE)
            {
                continue;
            }

            if (!result.isEmpty() && result.constLast().id == model.id)
            {
                result.last() = model;
            }
            else
            {
                result.append(model);
            }
        }

        return result;
    }();

    return models;
}

/*
 * Lists the files of a model in the sizes for other graphics cards, complete or not. They are left over
 * from an older version or another graphics card.
 *
 * Parameters:
 * - model: Model that is used.
 * - folder: Folder of the models.
 *
 * Returns: Paths of the files that exist.
 */
static QStringList otherSizes(const ModelInfo &model, const QString &folder)
{
    QStringList result;

    for (const ModelInfo &other : catalog())
    {
        if (other.id != model.id || other.file == model.file)
        {
            continue;
        }

        for (const QString &path : { folder + QLatin1Char('/') + other.file, folder + QLatin1Char('/') + other.file + QLatin1String(PART) })
        {
            if (QFile::exists(path))
            {
                result.append(path);
            }
        }
    }

    return result;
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

    for (const ModelInfo &model : choices())
    {
        result.append(tr("%1 (download %2, memory %3)").arg(model.name, gigabytes(model.size), gigabytes(model.memory)));
    }

    return result;
}

int ModelStore::current() const
{
    const QString id = m_settings_ptr->labelModel(Settings::LabelLocal);

    for (int i = 0; i < choices().size(); ++i)
    {
        if (choices().at(i).id == id)
        {
            return i;
        }
    }

    return 0;
}

void ModelStore::setCurrent(int index)
{
    // A running download belongs to the chosen model
    if (index < 0 || index >= choices().size() || index == current() || m_downloading)
    {
        return;
    }

    m_settings_ptr->setLabelModel(Settings::LabelLocal, choices().at(index).id);
    m_status.clear();
    m_failed = false;
    emit changed();
    emit modelChanged();
}

const ModelInfo &ModelStore::info() const
{
    return choices().at(current());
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

bool ModelStore::removable() const
{
    return installed() || partial() || !otherSizes(info(), QFileInfo(path()).path()).isEmpty();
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

    for (const QString &other : otherSizes(info(), QFileInfo(path()).path()))
    {
        m_failed = !QFile::remove(other) || m_failed;
    }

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
            // The new size takes the place of the old one
            for (const QString &other : otherSizes(info(), QFileInfo(path()).path()))
            {
                QFile::remove(other);
            }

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
