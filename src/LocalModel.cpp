#include "LocalModel.h"

#include "SecureMemory.h"

#include <ggml-backend.h>
#include <llama.h>

#include <QCoreApplication>
#include <QDir>
#include <QList>
#include <QPair>

#include <algorithm>
#include <cmath>
#include <mutex>

#include <intrin.h>
#include <windows.h>

// Longest prompt, in tokens
static const int CONTEXT_TOKENS = 4096;
// Tokens the processor works on at once
static const int BATCH_TOKENS = 512;
// Memory of the graphics card that stays free for other programs, in bytes
static const size_t GPU_SPARE = 400 * 1000 * 1000;
// Longest text the model writes, in tokens
static const int DRAFT_TOKENS = 700;
// The same for a large message
static const int LARGE_DRAFT_TOKENS = 1400;
// How the next token of a text is chosen: among the best ones, with little chance and without endless repetition
static const int DRAFT_TOP_K = 40;
static const float DRAFT_TOP_P = 0.9f;
static const float DRAFT_TEMPERATURE = 0.4f;
static const float DRAFT_REPEAT = 1.05f;
// Number of last tokens that count as repetition
static const int DRAFT_REPEAT_TOKENS = 128;
// Longest piece of text of one token, in bytes
static const int PIECE_BYTES = 256;

// Marks around the parts of a prompt, by LocalModel::Format
struct Marks
{
    // Before the instructions
    const char *system_ptr;
    // Between the instructions and a mail
    const char *user_ptr;
    // Between an answer and the next mail
    const char *next_ptr;
    // Between a mail and the answer
    const char *model_ptr;
};

static const Marks MARKS[] =
{
    { "<|im_start|>system\n", "<|im_end|>\n<|im_start|>user\n", "<|im_end|>\n<|im_start|>user\n",
      "<|im_end|>\n<|im_start|>assistant\n" },
    { "<|im_start|>system\n", "<|im_end|>\n<|im_start|>user\n", "<|im_end|>\n<|im_start|>user\n",
      "<|im_end|>\n<|im_start|>assistant\n<think>\n\n</think>\n\n" },
    { "<|turn>system\n", "<turn|>\n<|turn>user\n", "<turn|>\n<|turn>user\n", "<turn|>\n<|turn>model\n" },
    { "[SYSTEM_PROMPT]", "[/SYSTEM_PROMPT][INST]", "</s>[INST]", "[/INST]" },
    { "<|im_start|>system\n", "<|im_end|>\n<|im_start|>user\n", "<|im_end|>\n<|im_start|>user\n",
      "<|im_end|>\n<|im_start|>assistant\n<think></think>" }
};

/*
 * Turns text into tokens.
 *
 * Parameters:
 * - vocab_ptr: Vocabulary.
 * - text: Text.
 * - special: True when the text holds marks of the prompt format; false for mails, which must not add any.
 * - begin: True to add the mark for the beginning.
 *
 * Returns: Tokens.
 */
static std::vector<int32_t> tokenize(const llama_vocab *vocab_ptr, const QByteArray &text, bool special, bool begin = false)
{
    std::vector<int32_t> tokens(static_cast<size_t>(text.size()) + 8);
    const int count = llama_tokenize(vocab_ptr, text.constData(), static_cast<int32_t>(text.size()), tokens.data(),
                                     static_cast<int32_t>(tokens.size()), begin, special);
    tokens.resize(static_cast<size_t>(std::max(0, count)));

    return tokens;
}

/*
 * Returns: Mails with the right letters. They show the model what is meant; tests must not use them.
 */
static QList<QPair<LabelInput, char>> examples()
{
    return
    {
        { { QStringLiteral("Bojan"), QStringLiteral("bojan@example.net"), QStringLiteral("Sestanek"),
            QStringLiteral("Ali ti ustreza sestanek v ponedeljek ob devetih?"), false, false, true }, 'A' },
        { { QStringLiteral("Parcel"), QStringLiteral("no-reply@example.net"), QStringLiteral("Invoice 12"),
            QStringLiteral("Your invoice is attached. This is an automatic message."), false, true, false }, 'E' },
        { { QStringLiteral("Karin"), QStringLiteral("karin@example.net"), QStringLiteral("Danke"),
            QStringLiteral("Vielen Dank, alles ist angekommen."), false, false, true }, 'B' },
        { { QStringLiteral("Museum"), QStringLiteral("news@example.net"), QStringLiteral("Museum news"),
            QStringLiteral("This month: two new exhibitions and a lecture. Unsubscribe at any time."), true, false, false }, 'D' },
        { { QStringLiteral("Server"), QStringLiteral("no-reply@example.net"), QStringLiteral("Backup"),
            QStringLiteral("Varnostna kopija je končana. To je samodejno obvestilo."), false, true, false }, 'C' },
        { { QStringLiteral("Bank"), QStringLiteral("x@login.example"), QStringLiteral("Hitno"),
            QStringLiteral("Potvrdite lozinku i PIN odmah ili gubite novac."), false, false, false }, 'F' }
    };
}

void LocalModel::loadBackends()
{
    static std::once_flag once;
    std::call_once(once, []()
    {
        // Nothing is written to a console or log
        llama_log_set([](ggml_log_level, const char *, void *)
        {
        }, nullptr);
        const QDir folder(QCoreApplication::applicationDirPath());

        for (const char *name_ptr : { "ggml-vulkan.dll", "ggml-cpu.dll" })
        {
            ggml_backend_load(folder.filePath(QLatin1String(name_ptr)).toUtf8().constData());
        }

        llama_backend_init();
    });
}

LocalModel::~LocalModel()
{
    unload();
}

bool LocalModel::supported()
{
    int basic[4] = {};
    int extended[4] = {};
    __cpuid(basic, 0);

    if (basic[0] < 7)
    {
        return false;
    }

    __cpuid(basic, 1);
    __cpuidex(extended, 7, 0);
    const bool fma = (basic[2] & (1 << 12)) != 0;
    const bool f16c = (basic[2] & (1 << 29)) != 0;
    const bool bmi2 = (extended[1] & (1 << 8)) != 0;

    // Windows also checks that it saves the wide registers
    return IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE) && fma && f16c && bmi2;
}

QString LocalModel::findGpu(qint64 memory)
{
    if (!supported())
    {
        return QString();
    }

    loadBackends();
    MEMORYSTATUSEX status = {};
    status.dwLength = sizeof(status);
    GlobalMemoryStatusEx(&status);
    const size_t wanted = static_cast<size_t>(memory) + GPU_SPARE;

    // Cards with their own memory are the fastest
    for (const enum ggml_backend_dev_type type : { GGML_BACKEND_DEVICE_TYPE_GPU, GGML_BACKEND_DEVICE_TYPE_IGPU })
    {
        for (size_t i = 0; i < ggml_backend_dev_count(); ++i)
        {
            ggml_backend_dev_t device_ptr = ggml_backend_dev_get(i);

            if (ggml_backend_dev_type(device_ptr) != type)
            {
                continue;
            }

            size_t free = 0;
            size_t total = 0;
            ggml_backend_dev_memory(device_ptr, &free, &total);
            const bool shared = type == GGML_BACKEND_DEVICE_TYPE_IGPU;

            if (free >= wanted && (!shared || status.ullAvailPhys >= wanted))
            {
                return QString::fromUtf8(ggml_backend_dev_name(device_ptr));
            }
        }
    }

    return QString();
}

bool LocalModel::load(const QString &path, Format format, int threads, const QString &gpu, const std::function<bool()> &stop)
{
    unload();

    if (!supported())
    {
        return false;
    }

    m_format = format;
    m_stop = stop;
    loadBackends();
    llama_model_params modelParams = llama_model_default_params();
    // Without a list llama.cpp would use every graphics card it finds
    ggml_backend_dev_t devices[2] = { gpu.isEmpty() ? nullptr : ggml_backend_dev_by_name(gpu.toUtf8().constData()), nullptr };

    if (!gpu.isEmpty() && devices[0] == nullptr)
    {
        return false;
    }

    modelParams.devices = devices;
    // All layers or none
    modelParams.n_gpu_layers = gpu.isEmpty() ? 0 : -1;
    modelParams.progress_callback = [](float, void *self_ptr)
    {
        return !static_cast<LocalModel *>(self_ptr)->m_stop();
    };
    modelParams.progress_callback_user_data = this;
    m_model_ptr = llama_model_load_from_file(path.toUtf8().constData(), modelParams);

    if (m_model_ptr == nullptr)
    {
        return false;
    }

    llama_context_params contextParams = llama_context_default_params();
    contextParams.n_ctx = CONTEXT_TOKENS;
    contextParams.n_batch = BATCH_TOKENS;
    contextParams.n_threads = threads;
    contextParams.n_threads_batch = threads;
    contextParams.abort_callback = [](void *self_ptr)
    {
        return static_cast<LocalModel *>(self_ptr)->m_stop();
    };
    contextParams.abort_callback_data = this;
    m_context_ptr = llama_init_from_model(m_model_ptr, contextParams);

    if (m_context_ptr == nullptr)
    {
        unload();

        return false;
    }

    m_batch_ptr = llama_batch_ext_init(m_context_ptr);
    const llama_vocab *vocab_ptr = llama_model_get_vocab(m_model_ptr);
    const Marks &marks = MARKS[format];
    std::vector<int32_t> prefix = tokenize(vocab_ptr, marks.system_ptr, true, true);
    const auto append = [&prefix](const std::vector<int32_t> &tokens)
    {
        prefix.insert(prefix.end(), tokens.begin(), tokens.end());
    };
    append(tokenize(vocab_ptr, LabelPrompt::instructions().toUtf8()
                                   + "\nAnswer with one letter only: A = reply, B = message, C = archive, D = newsletter, E = receipt, F = spam.", false));

    append(tokenize(vocab_ptr, marks.user_ptr, true));

    for (const QPair<LabelInput, char> &example : examples())
    {
        append(tokenize(vocab_ptr, LabelPrompt::describe(example.first).toUtf8(), false));
        append(tokenize(vocab_ptr, marks.model_ptr, true));
        append(tokenize(vocab_ptr, QByteArray(1, example.second), false));
        append(tokenize(vocab_ptr, marks.next_ptr, true));
    }

    if (!read(prefix, 0))
    {
        unload();

        return false;
    }

    m_prefix = static_cast<int>(prefix.size());
    m_state.resize(llama_state_seq_get_size(m_context_ptr, 0));
    m_state.resize(llama_state_seq_get_data(m_context_ptr, m_state.data(), m_state.size(), 0));

    // Some models write a space before the letter
    for (int i = 0; i < LABEL_COUNT; ++i)
    {
        const char letter = static_cast<char>('A' + i);
        m_letters[i].clear();

        for (const QByteArray &text : { QByteArray(1, letter), QByteArray(" ") + letter })
        {
            const std::vector<int32_t> tokens = tokenize(vocab_ptr, text, false);

            if (tokens.size() == 1)
            {
                m_letters[i].push_back(tokens.front());
            }
        }

        if (m_letters[i].empty())
        {
            unload();

            return false;
        }
    }

    m_path = path;

    return true;
}

QString LocalModel::path() const
{
    return m_path;
}

bool LocalModel::ask(const LabelInput &input, Answer &answer, const std::function<bool()> &stop)
{
    if (m_path.isEmpty())
    {
        return false;
    }

    m_stop = stop;

    // Only letters are labels; their order is the one of LabelPrompt::instructions
    static const LabelPrompt::Label LABELS[LABEL_COUNT] = { LabelPrompt::Reply, LabelPrompt::Message, LabelPrompt::Archive,
                                                            LabelPrompt::Newsletter, LabelPrompt::Receipt, LabelPrompt::Spam };
    const llama_vocab *vocab_ptr = llama_model_get_vocab(m_model_ptr);
    QByteArray text = LabelPrompt::describe(input).toUtf8();
    std::vector<int32_t> tokens = tokenize(vocab_ptr, text, false);
    SecureMemory::wipe(text);
    // Unusual characters can need several tokens each
    const std::vector<int32_t> tail = tokenize(vocab_ptr, MARKS[m_format].model_ptr, true);
    tokens.resize(std::min(tokens.size(), static_cast<size_t>(CONTEXT_TOKENS - m_prefix) - tail.size()));
    tokens.insert(tokens.end(), tail.begin(), tail.end());
    answer.tokens = static_cast<int>(tokens.size());

    llama_memory_clear(llama_get_memory(m_context_ptr), false);
    const bool ok = llama_state_seq_set_data(m_context_ptr, m_state.data(), m_state.size(), 0) > 0 && read(tokens, m_prefix);

    if (ok)
    {
        const float *logits_ptr = llama_get_logits_ith(m_context_ptr, -1);
        const int size = llama_vocab_n_tokens(vocab_ptr);
        const float top = *std::max_element(logits_ptr, logits_ptr + size);
        double all = 0;

        for (int i = 0; i < size; ++i)
        {
            all += std::exp(static_cast<double>(logits_ptr[i] - top));
        }

        double values[LABEL_COUNT] = {};
        double sum = 0;

        for (int i = 0; i < LABEL_COUNT; ++i)
        {
            for (const int32_t token : m_letters[i])
            {
                values[i] += std::exp(static_cast<double>(logits_ptr[token] - top));
            }

            sum += values[i];
        }

        const int best = static_cast<int>(std::max_element(values, values + LABEL_COUNT) - values);
        answer.label = LABELS[best];
        answer.sure = sum > 0 ? values[best] / sum : 0;
        answer.share = sum / all;
    }

    // The mail does not stay in memory
    llama_memory_clear(llama_get_memory(m_context_ptr), true);
    llama_batch_ext_clear(m_batch_ptr);
    SecureMemory::wipe(tokens.data(), tokens.size() * sizeof(int32_t));

    return ok;
}

bool LocalModel::write(const DraftInput &input, QString &text, const std::function<bool()> &stop)
{
    if (m_path.isEmpty())
    {
        return false;
    }

    m_stop = stop;
    const int limit = input.size == DraftInput::Large ? LARGE_DRAFT_TOKENS : DRAFT_TOKENS;
    const llama_vocab *vocab_ptr = llama_model_get_vocab(m_model_ptr);
    const Marks &marks = MARKS[m_format];
    std::vector<int32_t> tokens = tokenize(vocab_ptr, marks.system_ptr, true, true);
    const auto append = [&tokens](const std::vector<int32_t> &more)
    {
        tokens.insert(tokens.end(), more.begin(), more.end());
    };
    append(tokenize(vocab_ptr, DraftPrompt::instructions(input).toUtf8(), false));
    append(tokenize(vocab_ptr, marks.user_ptr, true));
    QByteArray mail = DraftPrompt::describe(input).toUtf8();
    append(tokenize(vocab_ptr, mail, false));
    SecureMemory::wipe(mail);
    // Unusual characters can need several tokens each; the text needs room too
    const std::vector<int32_t> tail = tokenize(vocab_ptr, marks.model_ptr, true);
    tokens.resize(std::min(tokens.size(), static_cast<size_t>(CONTEXT_TOKENS - limit) - tail.size()));
    append(tail);

    llama_sampler *sampler_ptr = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(sampler_ptr, llama_sampler_init_top_k(DRAFT_TOP_K));
    llama_sampler_chain_add(sampler_ptr, llama_sampler_init_penalties(llama_vocab_n_tokens(vocab_ptr), DRAFT_REPEAT_TOKENS, DRAFT_REPEAT, 0, 0));
    llama_sampler_chain_add(sampler_ptr, llama_sampler_init_top_p(DRAFT_TOP_P, 1));
    llama_sampler_chain_add(sampler_ptr, llama_sampler_init_temp(DRAFT_TEMPERATURE));
    llama_sampler_chain_add(sampler_ptr, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));

    llama_memory_clear(llama_get_memory(m_context_ptr), false);
    bool ok = read(tokens, 0);
    bool complete = false;
    int position = static_cast<int>(tokens.size());
    // Characters can be split over tokens, so bytes are collected
    QByteArray bytes;

    for (int i = 0; ok && !complete && i < limit; ++i)
    {
        const int32_t token = llama_sampler_sample(sampler_ptr, m_context_ptr, -1);
        complete = llama_vocab_is_eog(vocab_ptr, token);

        if (!complete)
        {
            char piece[PIECE_BYTES];
            const int size = llama_token_to_piece(vocab_ptr, token, piece, PIECE_BYTES, 0, false);
            bytes.append(piece, std::max(0, size));
            ok = !stop() && read({ token }, position++);
        }
    }

    // A text that was cut still ends with a whole character
    text = ok ? QString::fromUtf8(bytes) : QString();

    while (text.endsWith(QChar::ReplacementCharacter))
    {
        text.chop(1);
    }

    llama_sampler_free(sampler_ptr);
    // Neither the mail nor the text stays in memory
    llama_memory_clear(llama_get_memory(m_context_ptr), true);
    llama_batch_ext_clear(m_batch_ptr);
    SecureMemory::wipe(bytes);
    SecureMemory::wipe(tokens.data(), tokens.size() * sizeof(int32_t));

    return ok;
}

void LocalModel::unload()
{
    m_path.clear();
    m_state = std::vector<uint8_t>();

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

bool LocalModel::read(const std::vector<int32_t> &tokens, int start)
{
    for (size_t from = 0; from < tokens.size(); from += BATCH_TOKENS)
    {
        const size_t to = std::min(tokens.size(), from + BATCH_TOKENS);

        // The graphics card cannot be stopped within a batch
        if (m_stop())
        {
            return false;
        }

        llama_batch_ext_clear(m_batch_ptr);

        for (size_t i = from; i < to; ++i)
        {
            const int32_t index = llama_batch_ext_add_token(m_batch_ptr, 0, tokens[i]);
            const llama_pos position = start + static_cast<llama_pos>(i);
            llama_batch_ext_set_pos(m_batch_ptr, index, &position);
        }

        llama_batch_ext_set_output_logits(m_batch_ptr, static_cast<int32_t>(to - from) - 1, true);

        if (llama_process(m_context_ptr, LLAMA_PROCESS_TYPE_DECODE, m_batch_ptr) != 0)
        {
            return false;
        }
    }

    return !tokens.empty();
}
