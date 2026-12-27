#pragma once

#include <QJsonObject>
#include <QString>

// What a language model reads to write the first text of an answer or a forwarded mail. Nothing
// else leaves BreezeMail: no addresses, no recipients and no attachments.
struct DraftInput
{
    // Kind of the new mail
    enum Kind
    {
        Reply = 0,      // To the sender
        ReplyAll = 1,   // To the sender and all recipients
        Forward = 2     // To somebody who does not know the mail
    };

    // Kind of text, in the order of ContactStore::Type and of the box in WriteDialog.qml
    enum Style
    {
        Family = 0,         // To a family member
        Friend = 1,         // To a friend
        Colleague = 2,      // To a colleague
        Acquaintance = 3,   // To an acquaintance
        Formal = 4          // To an office, a company or a stranger
    };

    // Length of the text, in the order of the box in WriteDialog.qml
    enum Size
    {
        Small = 0,      // A few sentences
        Medium = 1,     // One or two paragraphs
        Large = 2       // Several paragraphs
    };

    // Kind of the new mail
    Kind kind = Reply;
    // Kind of text
    Style style = Formal;
    // Length of the text
    Size size = Medium;
    // The user wrote the mail that is answered
    bool own = false;
    // A signature with the name of the user follows the text
    bool isSigned = false;
    // Name of the sender, empty when it is not known
    QString fromName;
    // Subject
    QString subject;
    // Plain text of the mail
    QString text;
    // What the user wants the text to say: short instructions separated by commas, can be empty
    QString wishes;
};

// Asks language models for the text of a mail and reads their answers. The mail comes from
// strangers and may try to talk to the model, so the text is only a proposal: BreezeMail shows
// it to the user as plain text and never sends it by itself.
namespace DraftPrompt
{
    // Longest instructions of the user, in characters
    constexpr int MAX_WISHES = 500;

    /*
     * Explains the task, the kind of text and the instructions of the user to the model.
     *
     * Parameters:
     * - input: Mail and wishes.
     *
     * Returns: Text.
     */
    QString instructions(const DraftInput &input);

    /*
     * Describes the mail to the model; long texts are cut.
     *
     * Parameters:
     * - input: Mail and wishes.
     *
     * Returns: Text.
     */
    QString describe(const DraftInput &input);

    /*
     * Builds a request for Claude (Messages API of Anthropic).
     *
     * Parameters:
     * - model: Model.
     * - input: Mail and wishes.
     *
     * Returns: Request.
     */
    QJsonObject claudeRequest(const QString &model, const DraftInput &input);

    /*
     * Builds a request for ChatGPT (Responses API of OpenAI).
     *
     * Parameters:
     * - model: Model.
     * - input: Mail and wishes.
     *
     * Returns: Request.
     */
    QJsonObject openAiRequest(const QString &model, const DraftInput &input);

    /*
     * Turns the answer of a model into the text of a mail: no invisible characters, limited length.
     *
     * Parameters:
     * - answer: Text the model wrote.
     *
     * Returns: Text, empty when nothing usable is left.
     */
    QString clean(const QString &answer);
}
