#include "LocalLabeler.h"

#include "breezemail_buildrun.h"

#include <QSettings>

#include <windows.h>

#ifdef BREEZE_TEST
static const char *const STORE_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail";
#else
static const char *const STORE_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMail\\BreezeMail";
#endif
// Stored only while a model starts on the graphics card
static const char *const GPU_MARK = "GpuStarting";

// Time without mails after which the memory of the model is freed, in milliseconds
static const int IDLE_MS = 60000;
// Smallest and largest number of processor threads
static const int MIN_THREADS = 2;
static const int MAX_THREADS = 8;
// A mail is an ordinary message unless the model is at least this sure of something else. A needless "reply" does
// less harm than a message taken for spam
static const double MIN_SURE = 0.6;
static const double MIN_SURE_REPLY = 0.5;

LocalLabeler::LocalLabeler(QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_worker_ptr(new QObject)
    , m_serial(0)
    , m_labelling(false)
{
    m_worker_ptr->moveToThread(&m_thread);
    m_idle.setSingleShot(true);
    m_idle.setInterval(IDLE_MS);
    connect(&m_idle, &QTimer::timeout, this, &LocalLabeler::unload);
}

LocalLabeler::~LocalLabeler()
{
    // Nobody waits for the texts any more
    release();
    m_thread.quit();
    m_thread.wait();
    delete m_worker_ptr;
}

void LocalLabeler::label(const QString &path, const ModelInfo &info, const LabelInput &input, const AiClient::Callback &callback)
{
    wake();
    m_labelling = true;
    const int serial = m_serial;
    QMetaObject::invokeMethod(m_worker_ptr, [this, serial, path, format = info.format, memory = info.memory, input, callback]()
    {
        const auto stop = [this, serial]()
        {
            return serial != m_serial;
        };

        if (stop())
        {
            return;
        }

        AiResult result = prepare(path, format, memory, stop);

        if (result.error.isEmpty())
        {
            LocalModel::Answer answer;
            result.ok = m_model.ask(input, answer, stop);

            if (!result.ok)
            {
                result.error = tr("The language model gave no answer.");
            }
            else
            {
                const bool sure = answer.sure >= (answer.label == LabelPrompt::Reply ? MIN_SURE_REPLY : MIN_SURE);
                result.label = sure ? answer.label : LabelPrompt::Message;
            }
        }

        QMetaObject::invokeMethod(this, [this, serial, result, callback]()
        {
            if (serial == m_serial)
            {
                m_labelling = false;
                rest();
                callback(result);
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void LocalLabeler::write(const QString &path, const ModelInfo &info, const DraftInput &input, const std::shared_ptr<std::atomic_bool> &stop,
                         const AiClient::Callback &callback)
{
    wake();
    m_drafts.append({ stop, callback });
    QMetaObject::invokeMethod(m_worker_ptr, [this, stop, path, format = info.format, memory = info.memory, input]()
    {
        const auto stopped = [stop]()
        {
            return stop->load();
        };
        AiResult result;

        if (!stopped())
        {
            result = prepare(path, format, memory, stopped);
        }

        if (!stopped() && result.error.isEmpty())
        {
            result.ok = m_model.write(input, result.text, stopped);

            if (!result.ok)
            {
                result.error = tr("The language model gave no answer.");
            }
        }

        QMetaObject::invokeMethod(this, [this, stop, result]()
        {
            for (qsizetype i = 0; i < m_drafts.size(); ++i)
            {
                if (m_drafts.at(i).stop == stop)
                {
                    const Draft draft = m_drafts.takeAt(i);
                    rest();

                    if (!*stop)
                    {
                        draft.callback(result);
                    }

                    return;
                }
            }
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

void LocalLabeler::cancel()
{
    ++m_serial;
    m_labelling = false;

    // A loaded model is freed later when no other mail comes
    if (m_thread.isRunning())
    {
        rest();
    }
}

void LocalLabeler::unload()
{
    const QList<Draft> drafts = release();
    AiResult result;
    result.error = tr("The language model was stopped.");

    for (const Draft &draft : drafts)
    {
        draft.callback(result);
    }
}

void LocalLabeler::wake()
{
    m_idle.stop();

    if (!m_thread.isRunning())
    {
        m_thread.start(QThread::LowPriority);
    }
}

void LocalLabeler::rest()
{
    if (!m_labelling && m_drafts.isEmpty())
    {
        m_idle.start();
    }
}

AiResult LocalLabeler::prepare(const QString &path, LocalModel::Format format, qint64 memory, const std::function<bool()> &stop)
{
    AiResult result;

    if (m_model.path() == path)
    {
        return result;
    }

    m_model.unload();
    const int threads = qBound(MIN_THREADS, QThread::idealThreadCount() / 4, MAX_THREADS);

    // A faulty driver can end BreezeMail. Then the mark is still there, and this version stays with the processor
    QSettings store(QString::fromLatin1(STORE_PATH), QSettings::NativeFormat);
    const QString version = QStringLiteral("%1.%2.%3").arg(BREEZE_VERSION_MAJOR).arg(BREEZE_VERSION_MINOR).arg(BREEZE_BUILDRUN);

    if (store.value(QString::fromLatin1(GPU_MARK)).toString() != version)
    {
        store.setValue(QString::fromLatin1(GPU_MARK), version);
        store.sync();
        const QString gpu = LocalModel::findGpu(memory);
        const bool ready = !gpu.isEmpty() && m_model.load(path, format, threads, gpu, stop);
        store.remove(QString::fromLatin1(GPU_MARK));

        if (ready)
        {
            return result;
        }

        if (stop())
        {
            result.error = tr("The language model was stopped.");

            return result;
        }
    }

    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    GlobalMemoryStatusEx(&status);

    if (status.ullAvailPhys < static_cast<DWORDLONG>(memory))
    {
        result.temporary = true;
        result.error = tr("There is not enough free memory for the language model.");
    }
    else if (!m_model.load(path, format, threads, QString(), stop))
    {
        result.error = tr("The language model cannot be loaded. Delete it in the settings and download it again.");
    }

    return result;
}

QList<LocalLabeler::Draft> LocalLabeler::release()
{
    ++m_serial;
    m_labelling = false;
    m_idle.stop();
    QList<Draft> unfinished;

    for (const Draft &draft : std::as_const(m_drafts))
    {
        // Those given up by their owner are not wanted any more
        if (!draft.stop->exchange(true))
        {
            unfinished.append(draft);
        }
    }

    m_drafts.clear();

    if (m_thread.isRunning())
    {
        QMetaObject::invokeMethod(m_worker_ptr, [this]()
        {
            m_model.unload();
        }, Qt::BlockingQueuedConnection);
    }

    return unfinished;
}
