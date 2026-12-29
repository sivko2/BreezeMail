#pragma once

#include "DraftPrompt.h"
#include "LabelPrompt.h"

#include <QString>

#include <cstdint>
#include <functional>
#include <vector>

struct llama_batch_ext;
struct llama_context;
struct llama_model;

// A small language model on this computer (llama.cpp), on the graphics card or the processor. For a label it never
// writes text: after one step the probabilities of the letters A to F are compared. It writes
// only when the user wants the text of a new mail. All functions of one object have to be
// called from the same thread.
class LocalModel
{
public:
    // Marks a model expects around the parts of a prompt
    enum Format
    {
        ChatMl,   // EuroLLM
        Qwen,     // Qwen 3.5, without thinking
        Gemma,    // Gemma 4, without thinking
        Mistral,  // Ministral 3
        Granite   // Granite 4.2, without thinking
    };

    // Answer of the model
    struct Answer
    {
        // Most probable label
        LabelPrompt::Label label = LabelPrompt::None;
        // Its share among all labels, 0 to 1
        double sure = 0;
        // Share of the letters among everything the model could say; low when a prompt does not fit the model
        double share = 0;
        // Length of the mail in tokens
        int tokens = 0;
    };

    LocalModel() = default;
    ~LocalModel();
    LocalModel(const LocalModel &) = delete;
    LocalModel &operator=(const LocalModel &) = delete;

    /*
     * Returns: True when the processor has the instructions the library was built for (AVX2 and others).
     */
    static bool supported();

    /*
     * Loads the parts of llama.cpp for the processor and for graphics cards, once. They are taken from the folder
     * of BreezeMail only. The one for graphics cards is missing without Vulkan. Needs a supported processor.
     */
    static void loadBackends();

    /*
     * Looks for a graphics card with enough free memory: first one of its own, then the graphics of the processor.
     *
     * Parameters:
     * - memory: Memory the model needs, in bytes.
     *
     * Returns: Name of the graphics card, empty when there is none.
     */
    static QString findGpu(qint64 memory);

    /*
     * Loads a model and lets it read the instructions.
     *
     * Parameters:
     * - path: File.
     * - format: Prompt format.
     * - threads: Number of processor threads.
     * - gpu: Name from findGpu, empty to use the processor.
     * - stop: Asked again and again while the model works; true gives up.
     *
     * Returns: False when it failed or was given up.
     */
    bool load(const QString &path, Format format, int threads, const QString &gpu, const std::function<bool()> &stop);

    /*
     * Returns: File of the loaded model, empty when there is none.
     */
    QString path() const;

    /*
     * Asks for the label of a mail. The mail is wiped from the memory of the model afterwards.
     *
     * Parameters:
     * - input: Mail.
     * - answer: Receives the answer.
     * - stop: Asked again and again while the model works; true gives up.
     *
     * Returns: False when it failed or was given up.
     */
    bool ask(const LabelInput &input, Answer &answer, const std::function<bool()> &stop);

    /*
     * Writes the text of a new mail. Everything is wiped from the memory of the model afterwards.
     *
     * Parameters:
     * - input: Mail and wishes.
     * - text: Receives the text.
     * - stop: Asked again and again while the model works; true gives up.
     *
     * Returns: False when it failed or was given up.
     */
    bool write(const DraftInput &input, QString &text, const std::function<bool()> &stop);

    /*
     * Frees the model.
     */
    void unload();

private:
    /*
     * Lets the model read tokens.
     *
     * Parameters:
     * - tokens: Tokens.
     * - start: Position of the first one.
     *
     * Returns: False when it failed or was given up.
     */
    bool read(const std::vector<int32_t> &tokens, int start);

    // Loaded file
    QString m_path;
    // Prompt format
    Format m_format = ChatMl;
    // Tells whether to give up
    std::function<bool()> m_stop;
    // Model
    llama_model *m_model_ptr = nullptr;
    // Working memory of the model
    llama_context *m_context_ptr = nullptr;
    // Tokens handed to the model
    llama_batch_ext *m_batch_ptr = nullptr;
    // Working memory after the instructions, which are the same for all mails
    std::vector<uint8_t> m_state;
    // Length of the instructions in tokens
    int m_prefix = 0;
    // Number of labels
    static const int LABEL_COUNT = 6;
    // Tokens of the letters
    std::vector<int32_t> m_letters[LABEL_COUNT];
};
