#pragma once

#include "AiClient.h"
#include "LabelModel.h"
#include "LocalModel.h"
#include "ModelStore.h"

#include <QObject>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <memory>

// Labels mails, and writes the text of new ones, with a language model on this computer, or labels
// them with the small model that comes with BreezeMail. The model works in its own thread with low priority; it is loaded for the first mail and freed
// when there is nothing to do.
class LocalLabeler : public QObject
{
    Q_OBJECT

public:
    /*
     * Starts the thread.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit LocalLabeler(QObject *parent_ptr = nullptr);
    ~LocalLabeler() override;

    /*
     * Asks for the label of a mail.
     *
     * Parameters:
     * - path: File of the model.
     * - info: Model.
     * - input: Mail.
     * - callback: Receives the answer.
     */
    void label(const QString &path, const ModelInfo &info, const LabelInput &input, const AiClient::Callback &callback);

    /*
     * Asks the small model that comes with BreezeMail for the label of a mail.
     *
     * Parameters:
     * - input: Mail.
     * - callback: Receives the answer with its probability.
     */
    void classify(const LabelInput &input, const AiClient::Callback &callback);

    /*
     * Asks for the text of a new mail.
     *
     * Parameters:
     * - path: File of the model.
     * - info: Model.
     * - input: Mail and wishes.
     * - stop: Raised by the caller to give up; the callback is not called then.
     * - callback: Receives the answer, also when the model is freed meanwhile.
     */
    void write(const QString &path, const ModelInfo &info, const DraftInput &input, const std::shared_ptr<std::atomic_bool> &stop,
               const AiClient::Callback &callback);

    /*
     * Gives up all labels; callbacks are not called.
     */
    void cancel();

    /*
     * Gives up all work and frees the model. Its file is not in use any more when this returns.
     */
    void unload();

private:
    // Text being written
    struct Draft
    {
        // Gives up when raised
        std::shared_ptr<std::atomic_bool> stop;
        // Receives the answer
        AiClient::Callback callback;
    };

    /*
     * Starts the thread and keeps the model.
     */
    void wake();

    /*
     * Frees the model later when there is no work left.
     */
    void rest();

    /*
     * Runs work for a label in the thread, unless it was given up meanwhile.
     *
     * Parameters:
     * - work: Returns the answer; its parameter tells whether to give up.
     * - callback: Receives the answer.
     */
    void ask(const std::function<AiResult(const std::function<bool()> &stop)> &work, const AiClient::Callback &callback);

    /*
     * Loads a model, unless it is loaded already. Runs in the thread.
     *
     * Parameters:
     * - path: File of the model.
     * - format: Prompt format.
     * - memory: Memory the model needs, in bytes.
     * - stop: True gives up.
     *
     * Returns: Answer with the error; without error text when the model is ready.
     */
    AiResult prepare(const QString &path, LocalModel::Format format, qint64 memory, const std::function<bool()> &stop);

    /*
     * Frees the model and gives up all work.
     *
     * Returns: Texts that were not finished.
     */
    QList<Draft> release();

    // Thread of the model
    QThread m_thread;
    // Lives in the thread and receives its work
    QObject *m_worker_ptr;
    // Used in the thread only
    LocalModel m_model;
    // Small model for labels, used in the thread only
    LabelModel m_labelModel;
    // Raised by cancel; labels with an older number are given up
    std::atomic_int m_serial;
    // A label is wanted
    bool m_labelling;
    // Texts being written
    QList<Draft> m_drafts;
    // Frees the model after a while without mails
    QTimer m_idle;
};
