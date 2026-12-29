#include "LabelModel.h"

#include "LocalModel.h"
#include "SecureMemory.h"

#include <llama.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <cmath>

// Name of the file next to BreezeMail.exe
static const char *const FILE_NAME = "labels.gguf";
// Longest mail in tokens; the model was trained with as many (MAX_TOKENS in tools/labeltrain/train.py)
static const int MAX_TOKENS = 256;

LabelPrompt::Label LabelModel::Answer::best() const
{
    return static_cast<LabelPrompt::Label>(LabelPrompt::Reply + (std::max_element(chances, chances + LABEL_COUNT) - chances));
}

double LabelModel::Answer::chance(LabelPrompt::Label label) const
{
    return label == LabelPrompt::None ? 0 : chances[label - LabelPrompt::Reply];
}

LabelModel::~LabelModel()
{
    unload();
}

QString LabelModel::path()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QLatin1String(FILE_NAME));
}

bool LabelModel::available()
{
    return LocalModel::supported() && QFile::exists(path());
}

bool LabelModel::load(const QString &file, int threads)
{
    unload();

    if (!LocalModel::supported())
    {
        return false;
    }

    LocalModel::loadBackends();
    llama_model_params modelParams = llama_model_default_params();
    // Only the processor: it is fast enough, and no driver of a graphics card can fail
    ggml_backend_dev_t devices[1] = { nullptr };
    modelParams.devices = devices;
    modelParams.n_gpu_layers = 0;
    m_model_ptr = llama_model_load_from_file(file.toUtf8().constData(), modelParams);

    // Another model would answer something else
    if (m_model_ptr == nullptr || llama_model_n_cls_out(m_model_ptr) != LABEL_COUNT)
    {
        unload();

        return false;
    }

    llama_context_params contextParams = llama_context_default_params();
    contextParams.n_ctx = MAX_TOKENS;
    // An encoder reads the whole mail at once
    contextParams.n_batch = MAX_TOKENS;
    contextParams.n_ubatch = MAX_TOKENS;
    contextParams.n_threads = threads;
    contextParams.n_threads_batch = threads;
    contextParams.embeddings = true;
    contextParams.pooling_type = LLAMA_POOLING_TYPE_RANK;
    m_context_ptr = llama_init_from_model(m_model_ptr, contextParams);

    if (m_context_ptr == nullptr)
    {
        unload();

        return false;
    }

    m_batch_ptr = llama_batch_ext_init(m_context_ptr);

    return true;
}

bool LabelModel::loaded() const
{
    return m_batch_ptr != nullptr;
}

bool LabelModel::ask(const LabelInput &input, Answer &answer)
{
    if (!loaded())
    {
        return false;
    }

    const llama_vocab *vocab_ptr = llama_model_get_vocab(m_model_ptr);
    QByteArray text = LabelPrompt::describe(input).toUtf8();
    std::vector<int32_t> tokens(static_cast<size_t>(text.size()) + 8);
    // Marks of the model written in a mail are ordinary text
    const int count = llama_tokenize(vocab_ptr, text.constData(), static_cast<int32_t>(text.size()), tokens.data(),
                                     static_cast<int32_t>(tokens.size()), false, false);
    SecureMemory::wipe(text);
    // Room for the marks at the beginning and the end
    tokens.resize(static_cast<size_t>(std::clamp(count, 0, MAX_TOKENS - 2)));
    tokens.insert(tokens.begin(), llama_vocab_bos(vocab_ptr));
    tokens.push_back(llama_vocab_eos(vocab_ptr));
    llama_batch_ext_clear(m_batch_ptr);

    for (size_t i = 0; i < tokens.size(); ++i)
    {
        const int32_t index = llama_batch_ext_add_token(m_batch_ptr, 0, tokens[i]);
        const llama_pos position = static_cast<llama_pos>(i);
        llama_batch_ext_set_pos(m_batch_ptr, index, &position);
        llama_batch_ext_set_output_embd(m_batch_ptr, index, true);
    }

    const bool done = count > 0 && llama_process(m_context_ptr, LLAMA_PROCESS_TYPE_ENCODE, m_batch_ptr) == 0;
    const float *values_ptr = done ? llama_get_embeddings_seq(m_context_ptr, 0) : nullptr;

    if (values_ptr != nullptr)
    {
        const float top = *std::max_element(values_ptr, values_ptr + LABEL_COUNT);
        double sum = 0;

        for (int i = 0; i < LABEL_COUNT; ++i)
        {
            answer.chances[i] = std::exp(static_cast<double>(values_ptr[i] - top));
            sum += answer.chances[i];
        }

        for (double &chance : answer.chances)
        {
            chance /= sum;
        }
    }

    // The mail does not stay in memory
    llama_batch_ext_clear(m_batch_ptr);
    SecureMemory::wipe(tokens.data(), tokens.size() * sizeof(int32_t));

    return values_ptr != nullptr && std::isfinite(answer.chances[0]);
}

void LabelModel::unload()
{
    if (m_batch_ptr != nullptr)
    {
        llama_batch_ext_free(m_batch_ptr);
        m_batch_ptr = nullptr;
    }

    if (m_context_ptr != nullptr)
    {
        llama_free(m_context_ptr);
        m_context_ptr = nullptr;
    }

    if (m_model_ptr != nullptr)
    {
        llama_model_free(m_model_ptr);
        m_model_ptr = nullptr;
    }
}
