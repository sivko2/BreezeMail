#pragma once

#include "LabelPrompt.h"

#include <QString>

#include <cstdint>
#include <vector>

struct llama_batch_ext;
struct llama_context;
struct llama_model;

// The small model that comes with BreezeMail and does nothing but label mails (tools/labeltrain makes it). It is an
// encoder: it reads a mail once and answers with one probability for every label, so it needs only a moment on the
// processor. The probabilities are calibrated: of the mails with 80 %, about 80 of 100 are right. All functions of
// one object have to be called from the same thread.
class LabelModel
{
public:
    // Number of labels
    static const int LABEL_COUNT = 6;

    // Answer of the model
    struct Answer
    {
        // Probabilities in the order of LabelPrompt::Label, without None; their sum is 1
        double chances[LABEL_COUNT] = {};

        /*
         * Returns: Most probable label.
         */
        LabelPrompt::Label best() const;

        /*
         * Tells how probable a label is.
         *
         * Parameters:
         * - label: Label.
         *
         * Returns: Probability, 0 to 1.
         */
        double chance(LabelPrompt::Label label) const;
    };

    LabelModel() = default;
    ~LabelModel();
    LabelModel(const LabelModel &) = delete;
    LabelModel &operator=(const LabelModel &) = delete;

    /*
     * Returns: File of the model, next to BreezeMail.exe.
     */
    static QString path();

    /*
     * Returns: True when the file is there and this computer can run it.
     */
    static bool available();

    /*
     * Loads the model.
     *
     * Parameters:
     * - file: File.
     * - threads: Number of processor threads.
     *
     * Returns: False when it failed.
     */
    bool load(const QString &file, int threads);

    /*
     * Returns: True when a model is loaded.
     */
    bool loaded() const;

    /*
     * Asks for the label of a mail. The mail is wiped from the memory of the model afterwards.
     *
     * Parameters:
     * - input: Mail.
     * - answer: Receives the probabilities.
     *
     * Returns: False when it failed.
     */
    bool ask(const LabelInput &input, Answer &answer);

    /*
     * Frees the model.
     */
    void unload();

private:
    // Model
    llama_model *m_model_ptr = nullptr;
    // Working memory of the model
    llama_context *m_context_ptr = nullptr;
    // Tokens handed to the model
    llama_batch_ext *m_batch_ptr = nullptr;
};
