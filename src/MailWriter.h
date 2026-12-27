#pragma once

#include "AiClient.h"
#include "DraftPrompt.h"

#include <QHash>
#include <QObject>
#include <QVariantMap>

#include <atomic>
#include <memory>

class LocalLabeler;
class MailEngine;
class ModelStore;

// Lets a language model write the first text of an answer or a forwarded mail. It works only
// when the user agrees for this one mail (WriteDialog.qml), with the services and models that
// are set up for labels, also when labels are off. The text is shown and never sent by itself.
class MailWriter : public QObject
{
    Q_OBJECT
    // Longest instructions of the user for a text, in characters
    Q_PROPERTY(int maxWishes READ maxWishes CONSTANT)

public:
    /*
     * Creates the writer.
     *
     * Parameters:
     * - mail_ptr: Mail engine.
     * - store_ptr: Models on this computer.
     * - local_ptr: Runs the model on this computer, shared with the labels.
     * - parent_ptr: Owning QObject.
     */
    MailWriter(MailEngine *mail_ptr, ModelStore *store_ptr, LocalLabeler *local_ptr, QObject *parent_ptr = nullptr);
    ~MailWriter() override;

    /*
     * Returns: Language models that can be used now (see Settings::LabelEngine): the one for labels first,
     * then the one on this computer and services with an API key. Empty when none is set up.
     */
    Q_INVOKABLE QList<int> engines() const;

    /*
     * Returns: Longest instructions of the user for a text, in characters.
     */
    int maxWishes() const;

    /*
     * Asks for a text; "finished" brings it.
     *
     * Parameters:
     * - token: Name of the new mail.
     * - values: "engine", "style" (DraftInput::Style), "size" (DraftInput::Size), "kind" (DraftInput::Kind), "own", "signed", "name", "subject", "text", "wishes" (instructions of the user).
     */
    Q_INVOKABLE void write(const QString &token, const QVariantMap &values);

    /*
     * Gives up a text; "finished" does not come any more.
     *
     * Parameters:
     * - token: Name of the new mail.
     */
    Q_INVOKABLE void cancel(const QString &token);

signals:
    // A text is ready; when "ok" is false, "text" is the error
    void finished(const QString &token, bool ok, const QString &text);

private:
    // Stop signs by mail; a raised one gives up the work
    using Stop = std::shared_ptr<std::atomic_bool>;

    /*
     * Tells whether a language model can be used now.
     *
     * Parameters:
     * - engine: Language model (see Settings::LabelEngine).
     *
     * Returns: True when it can.
     */
    bool ready(int engine) const;

    // Mail engine
    MailEngine *m_mail_ptr;
    // Models on this computer
    ModelStore *m_store_ptr;
    // Runs the model on this computer
    LocalLabeler *m_local_ptr;
    // Connection to the services
    AiClient m_client;
    // Texts being written, by mail
    QHash<QString, Stop> m_jobs;
};
