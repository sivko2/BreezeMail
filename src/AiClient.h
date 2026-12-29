#pragma once

#include "DohResolver.h"
#include "DraftPrompt.h"
#include "LabelPrompt.h"
#include "Settings.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include <functional>

// Answer of an AI service
struct AiResult
{
    // The service answered as wanted
    bool ok = false;
    // Trying again later can help
    bool temporary = false;
    // Seconds the service asks to wait, 0 when it does not say
    int waitSeconds = 0;
    // Error text, empty on success
    QString error;
    // Label of the mail
    LabelPrompt::Label label = LabelPrompt::None;
    // How probable the label is, in percent; 0 when the model does not tell it honestly
    int sure = 0;
    // Text of a new mail
    QString text;
    // Models the user can choose
    QStringList models;
};

// Talks to the AI service the user chose: Claude (api.anthropic.com) or ChatGPT
// (api.openai.com). Only encrypted connections over the route of the settings, no cookies.
class AiClient : public QObject
{
    Q_OBJECT

public:
    // Receives the answer
    using Callback = std::function<void(const AiResult &result)>;

    /*
     * Creates the client.
     *
     * Parameters:
     * - settings_ptr: Route and TLS version.
     * - resolver_ptr: Resolver for the direct route.
     * - parent_ptr: Owning QObject.
     */
    AiClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr = nullptr);

    /*
     * Asks for the label of a mail.
     *
     * Parameters:
     * - engine: Service (see Settings::LabelEngine).
     * - key: API key.
     * - model: Model.
     * - input: Mail.
     * - callback: Receives the answer.
     */
    void label(int engine, const QString &key, const QString &model, const LabelInput &input, const Callback &callback);

    /*
     * Asks for the text of a new mail.
     *
     * Parameters:
     * - engine: Service (see Settings::LabelEngine).
     * - key: API key.
     * - model: Model.
     * - input: Mail and wishes.
     * - callback: Receives the answer.
     */
    void write(int engine, const QString &key, const QString &model, const DraftInput &input, const Callback &callback);

    /*
     * Asks which models the key can use.
     *
     * Parameters:
     * - engine: Service (see Settings::LabelEngine).
     * - key: API key.
     * - callback: Receives the answer.
     */
    void listModels(int engine, const QString &key, const Callback &callback);

    /*
     * Gives up all requests; their callbacks are not called.
     */
    void cancel();

private:
    /*
     * Resolves the host and sends a request.
     *
     * Parameters:
     * - engine: Service.
     * - key: API key.
     * - path: Path with query.
     * - body: Request, empty to only read.
     * - read: Reads a good answer.
     * - callback: Receives the answer.
     */
    void request(int engine, const QString &key, const QString &path, const QByteArray &body,
                 const std::function<void(const QJsonObject &answer, AiResult &result)> &read, const Callback &callback);

    /*
     * Sends a request.
     *
     * Parameters:
     * - engine: Service.
     * - key: API key.
     * - path: Path with query.
     * - body: Request, empty to only read.
     * - address: Resolved address, empty when a proxy resolves the name.
     * - read: Reads a good answer.
     * - callback: Receives the answer.
     */
    void send(int engine, const QString &key, const QString &path, const QByteArray &body, const QString &address,
              const std::function<void(const QJsonObject &answer, AiResult &result)> &read, const Callback &callback);

    // Route and TLS version
    Settings *m_settings_ptr;
    // Resolver
    DohResolver *m_resolver_ptr;
    // Connections
    QNetworkAccessManager m_network;
    // Raised by cancel, so late answers are ignored
    int m_serial;
    // Running requests
    QList<QPointer<QNetworkReply>> m_replies;
};
