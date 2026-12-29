#pragma once

#include "AiClient.h"
#include "LocalLabeler.h"
#include "ModelStore.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

class MailEngine;

// Marks unread mails of the inbox with the help of a language model: reply, message, archive
// or spam. It is off until the user chooses a service, and it only marks: no mail is moved,
// deleted or changed. The labels are in memory only. The model is a service (AiClient) or
// runs on this computer (LocalLabeler).
class MailLabeler : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool hasKey READ hasKey NOTIFY changed)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY changed)
    Q_PROPERTY(QStringList models READ models NOTIFY changed)
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool failed READ failed NOTIFY changed)

public:
    /*
     * Creates the labeler.
     *
     * Parameters:
     * - mail_ptr: Mail engine.
     * - store_ptr: Models on this computer.
     * - parent_ptr: Owning QObject.
     */
    MailLabeler(MailEngine *mail_ptr, ModelStore *store_ptr, QObject *parent_ptr = nullptr);

    /*
     * Stores the API key of the chosen service, encrypted for the Windows account, and checks it.
     *
     * Parameters:
     * - key: API key, empty to remove it.
     */
    Q_INVOKABLE void setKey(const QString &key);

    /*
     * Asks the chosen service which models the key can use.
     */
    Q_INVOKABLE void loadModels();

    /*
     * Returns: Runs the model on this computer; there is only one, because it needs much memory.
     */
    LocalLabeler *local();

    /*
     * Returns: True when there is a key for the chosen service.
     */
    bool hasKey() const;

    /*
     * Returns: True when the chosen service has a key, or the chosen model is on this computer.
     */
    bool ready() const;

    /*
     * Returns: Model of the chosen service.
     */
    QString model() const;

    /*
     * Chooses the model of the chosen service.
     *
     * Parameters:
     * - value: Model.
     */
    void setModel(const QString &value);

    /*
     * Returns: Models to choose from; always contains the chosen one.
     */
    QStringList models() const;

    /*
     * Returns: True while the key is checked.
     */
    bool checking() const;

    /*
     * Returns: Result of the last check or request, for the user.
     */
    QString status() const;

    /*
     * Returns: True when the status is an error.
     */
    bool failed() const;

signals:
    // Anything shown in the settings changed
    void changed();

private:
    // Label of a mail
    struct Mark
    {
        // Label (see LabelPrompt::Label)
        int label = 0;
        // How probable it is, in percent; 0 when it is not known
        int sure = 0;
    };

    // Mail waiting for its label
    struct Job
    {
        // Account identifier
        QString account;
        // Folder
        QString folder;
        // Mail
        quint32 uid = 0;
        // Number of tries so far
        int tries = 0;
    };

    /*
     * Names a mail in the tables.
     *
     * Parameters:
     * - job: Mail.
     *
     * Returns: Key.
     */
    static QString keyOf(const Job &job);

    /*
     * Returns: API key of the chosen service.
     */
    QString apiKey() const;

    /*
     * Gives up unfinished work. Mails without a label can be asked for again.
     */
    void drop();

    /*
     * Forgets waiting mails, and starts again with the current settings.
     */
    void restart();

    /*
     * Shows known labels in the list and collects mails without one.
     */
    void scan();

    /*
     * Asks for the label of the next mail.
     */
    void next();

    /*
     * Handles the answer for a mail.
     *
     * Parameters:
     * - job: Mail.
     * - result: Answer.
     */
    void finish(const Job &job, const AiResult &result);

    // Mail engine
    MailEngine *m_mail_ptr;
    // Models on this computer
    ModelStore *m_store_ptr;
    // Connection to the services
    AiClient m_client;
    // Runs the model on this computer
    LocalLabeler m_local;
    // Service the labels come from
    int m_engine;
    // Labels by mail
    QHash<QString, Mark> m_labels;
    // Mails that were asked for, also those without a usable answer
    QSet<QString> m_asked;
    // Waiting mails
    QList<Job> m_queue;
    // A mail is being labelled
    bool m_busy;
    // A lasting error stopped the work until the settings change
    bool m_stopped;
    // Raised by restart, so late mails are ignored
    int m_serial;
    // Waits before a new try
    QTimer m_pause;
    // The key is being checked
    bool m_checking;
    // Models of the chosen service
    QStringList m_models;
    // Text for the settings
    QString m_status;
    // The text is an error
    bool m_failed;
};
