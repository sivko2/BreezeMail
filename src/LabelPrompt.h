#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

// What a language model reads about a mail. Nothing else leaves BreezeMail: no recipients,
// no attachments and no name of the user's account.
struct LabelInput
{
    // Sender, readable
    QString fromName;
    // Address of the sender
    QString fromEmail;
    // Subject
    QString subject;
    // Plain text of the mail
    QString text;
    // Sent to a mailing list or many recipients
    bool bulk = false;
    // Sent by a program
    bool automatic = false;
    // The sender is in the address book
    bool known = false;
};

// Asks language models for the kind of a mail and reads their answers. A mail comes from
// strangers and may try to talk to the model; the answer can only be one of six words, and
// BreezeMail only shows it.
namespace LabelPrompt
{
    // Kind of a mail
    enum Label
    {
        None = 0,       // Not known
        Reply = 1,      // The sender expects an answer
        Message = 2,    // Worth reading, no answer needed
        Archive = 3,    // Notifications and other routine mail
        Newsletter = 4, // News and offers the reader signed up for
        Receipt = 5,    // Receipts, invoices, confirmed orders
        Spam = 6        // Unwanted advertising or fraud
    };

    /*
     * Returns: Explanation of the labels for the model.
     */
    QString instructions();

    /*
     * Reads from the headers of a mail how it was sent.
     *
     * Parameters:
     * - raw: Mail or its beginning.
     * - input: Receives "bulk" and "automatic".
     */
    void readHeaders(const QByteArray &raw, LabelInput &input);

    /*
     * Describes a mail to the model; long texts are cut.
     *
     * Parameters:
     * - input: Mail.
     *
     * Returns: Text.
     */
    QString describe(const LabelInput &input);

    /*
     * Chooses the label that is shown for the answer of a model on this computer. A mail is an ordinary message
     * unless the model is sure enough of something else.
     *
     * Parameters:
     * - best: Most probable label.
     * - sure: Its probability, 0 to 1.
     *
     * Returns: Label.
     */
    Label choose(Label best, double sure);

    /*
     * Builds a request for Claude (Messages API of Anthropic).
     *
     * Parameters:
     * - model: Model.
     * - input: Mail.
     *
     * Returns: Request.
     */
    QJsonObject claudeRequest(const QString &model, const LabelInput &input);

    /*
     * Builds a request for ChatGPT (Responses API of OpenAI).
     *
     * Parameters:
     * - model: Model.
     * - input: Mail.
     *
     * Returns: Request.
     */
    QJsonObject openAiRequest(const QString &model, const LabelInput &input);

    /*
     * Reads an answer of Claude.
     *
     * Parameters:
     * - answer: Answer.
     *
     * Returns: Label, None when the model gave no usable one.
     */
    Label readClaude(const QJsonObject &answer);

    /*
     * Reads the text in an answer of Claude.
     *
     * Parameters:
     * - answer: Answer.
     *
     * Returns: Text, empty when the model refused or was cut off.
     */
    QString claudeText(const QJsonObject &answer);

    /*
     * Reads the text in an answer of ChatGPT.
     *
     * Parameters:
     * - answer: Answer.
     *
     * Returns: Text, empty when the model refused or was cut off.
     */
    QString openAiText(const QJsonObject &answer);

    /*
     * Tells whether a model of Claude has a setting for the depth of thinking.
     *
     * Parameters:
     * - model: Model.
     *
     * Returns: True when it has.
     */
    bool claudeKnowsEffort(const QString &model);

    /*
     * Tells whether a model of ChatGPT has a setting for the depth of thinking.
     *
     * Parameters:
     * - model: Model.
     *
     * Returns: True when it has.
     */
    bool openAiKnowsEffort(const QString &model);

    /*
     * Reads an answer of ChatGPT.
     *
     * Parameters:
     * - answer: Answer.
     *
     * Returns: Label, None when the model gave no usable one.
     */
    Label readOpenAi(const QJsonObject &answer);
}
