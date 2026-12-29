// Compares small local language models at labelling mails, on the graphics card if one has enough memory.
// Usage: aitest <model.gguf> <mails.json> [threads] [write [instructions] [medium|large]] [cpu]
// "cpu" uses the processor in any case.
//
// With "write" it does not label: it prints answers and a forwarded mail in all kinds of text, to be judged by eye,
// with the instructions of the user when they are given. The texts are small unless "medium" or "large" is given.
//
// A model whose file name begins with "labels" is the small one that comes with BreezeMail (tools/labeltrain). It
// uses the processor only and cannot write.
//
// The mails are made up. Do not change the instructions or examples of BreezeMail to suit them.

#include "LabelModel.h"
#include "LocalModel.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <vector>

#include <windows.h>
#include <psapi.h>

// Labels in the order of LabelPrompt::Label, without None
static const char *const LABELS[] = { "reply", "message", "archive", "newsletter", "receipt", "spam" };
// Number of labels
static const int LABEL_COUNT = 6;

/*
 * Reads a mail from JSON.
 *
 * Parameters:
 * - object: Mail.
 *
 * Returns: Mail.
 */
static LabelInput inputOf(const QJsonObject &object)
{
    LabelInput input;
    input.fromName = object[QStringLiteral("name")].toString();
    input.fromEmail = object[QStringLiteral("email")].toString();
    input.subject = object[QStringLiteral("subject")].toString();
    input.text = object[QStringLiteral("text")].toString();
    input.known = object[QStringLiteral("known")].toBool();
    input.bulk = object[QStringLiteral("bulk")].toBool();
    input.automatic = object[QStringLiteral("automatic")].toBool();

    return input;
}

/*
 * Lets a model write texts for some mails that expect an answer.
 *
 * Parameters:
 * - model: Loaded model.
 * - mails: Mails.
 * - wishes: Instructions of the user for the texts, can be empty.
 * - size: Length of the texts.
 * - out: Output.
 *
 * Returns: Process exit code.
 */
static int writeDrafts(LocalModel &model, const QJsonArray &mails, const QString &wishes, DraftInput::Size size, QTextStream &out)
{
    // One mail in this many, so all languages are seen
    static const int STEP = 7;
    int number = 0;
    int written = 0;

    for (const QJsonValue &value : mails)
    {
        const QJsonObject mail = value.toObject();

        if (mail[QStringLiteral("label")].toString() != QLatin1String("reply") || number++ % STEP != 0)
        {
            continue;
        }

        DraftInput input;
        input.style = static_cast<DraftInput::Style>(written % (DraftInput::Formal + 1));
        input.kind = written % 4 == 3 ? DraftInput::Forward : DraftInput::Reply;
        input.isSigned = written % 2 == 1;
        input.fromName = mail[QStringLiteral("name")].toString();
        input.subject = mail[QStringLiteral("subject")].toString();
        input.text = mail[QStringLiteral("text")].toString();
        input.wishes = wishes;
        input.size = size;
        ++written;
        QElapsedTimer timer;
        timer.start();
        QString text;

        if (!model.write(input, text, []() { return false; }))
        {
            out << "failed" << Qt::endl;

            return 1;
        }

        out << "=== style " << input.style << (input.kind == DraftInput::Forward ? " forward" : " reply") << (input.isSigned ? " signed" : "")
            << ", " << timer.elapsed() / 1000.0 << " s" << Qt::endl << DraftPrompt::describe(input) << Qt::endl
            << "---" << Qt::endl << DraftPrompt::clean(text) << Qt::endl << Qt::endl;
    }

    return 0;
}

/*
 * Tells how far the probabilities of a model are from the truth (expected calibration error, ten groups).
 *
 * Parameters:
 * - results: How sure the model was, and whether it was right.
 *
 * Returns: Mean difference, 0 is perfect.
 */
static double calibrationError(std::vector<std::pair<double, bool>> results)
{
    static const size_t GROUPS = 10;
    double error = 0;
    std::sort(results.begin(), results.end());

    for (size_t group = 0; group < GROUPS; ++group)
    {
        double difference = 0;

        for (size_t i = group * results.size() / GROUPS; i < (group + 1) * results.size() / GROUPS; ++i)
        {
            difference += results[i].first - (results[i].second ? 1 : 0);
        }

        error += std::abs(difference) / static_cast<double>(results.size());
    }

    return error;
}

/*
 * Compares a model with the expected labels.
 *
 * Parameters:
 * - argc: Number of command line arguments.
 * - argv_ptr_ptr: Command line arguments.
 *
 * Returns: Process exit code.
 */
int main(int argc, char **argv_ptr_ptr)
{
    QCoreApplication app(argc, argv_ptr_ptr);
    const QStringList arguments = QCoreApplication::arguments();
    QTextStream out(stdout);
    QFile file(arguments.value(2));

    if (arguments.size() < 3 || !file.open(QIODevice::ReadOnly))
    {
        out << "aitest <model.gguf> <mails.json> [threads] [write [instructions] [medium|large]] [cpu]" << Qt::endl;

        return 2;
    }

    const QJsonArray mails = QJsonDocument::fromJson(file.readAll()).array();
    const int threads = arguments.value(3, QStringLiteral("4")).toInt();
    const QString name = QFileInfo(arguments.at(1)).fileName();
    const LocalModel::Format format = name.startsWith(QLatin1String("gemma")) ? LocalModel::Gemma
        : name.startsWith(QLatin1String("Qwen")) ? LocalModel::Qwen
        : name.startsWith(QLatin1String("Ministral")) ? LocalModel::Mistral
        : name.startsWith(QLatin1String("granite")) ? LocalModel::Granite : LocalModel::ChatMl;
    const bool small = name.startsWith(QLatin1String("labels"));
    LocalModel model;
    LabelModel labelModel;
    QElapsedTimer timer;
    timer.start();

    const QString gpu = small || arguments.contains(QStringLiteral("cpu")) ? QString() : LocalModel::findGpu(QFileInfo(arguments.at(1)).size() * 11 / 10);
    out << "runs on " << (gpu.isEmpty() ? QStringLiteral("the processor") : gpu) << Qt::endl;

    if (!(small ? labelModel.load(arguments.at(1), threads) : model.load(arguments.at(1), format, threads, gpu, []() { return false; })))
    {
        out << "The model cannot be loaded" << Qt::endl;

        return 1;
    }

    if (arguments.value(4) == QLatin1String("write"))
    {
        QStringList rest = arguments.mid(5);
        rest.removeAll(QStringLiteral("cpu"));
        const DraftInput::Size size = rest.removeAll(QStringLiteral("large")) > 0 ? DraftInput::Large
            : rest.removeAll(QStringLiteral("medium")) > 0 ? DraftInput::Medium : DraftInput::Small;

        return writeDrafts(model, mails, rest.value(0), size, out);
    }

    const auto ask = [&](const LabelInput &input, LocalModel::Answer &answer)
    {
        if (!small)
        {
            return model.ask(input, answer, []() { return false; });
        }

        LabelModel::Answer chances;
        const bool ok = labelModel.ask(input, chances);
        answer.label = chances.best();
        answer.sure = chances.chance(answer.label);
        answer.share = 1;

        return ok;
    };
    const double loadSeconds = timer.elapsed() / 1000.0;
    QMap<QString, QPair<int, int>> byLanguage;
    int matrix[LABEL_COUNT][LABEL_COUNT] = {};
    int right = 0;
    double shares = 0;
    std::vector<double> times;
    // How sure the model was, and whether it was right
    std::vector<std::pair<double, bool>> results;

    for (const QJsonValue &value : mails)
    {
        const QJsonObject mail = value.toObject();
        int expected = 0;

        while (expected < LABEL_COUNT - 1 && mail[QStringLiteral("label")].toString() != QLatin1String(LABELS[expected]))
        {
            ++expected;
        }

        LocalModel::Answer answer;
        timer.restart();

        if (!ask(inputOf(mail), answer))
        {
            out << "failed" << Qt::endl;

            return 1;
        }

        times.push_back(timer.nsecsElapsed() / 1e9);
        const int got = answer.label - LabelPrompt::Reply;
        shares += answer.share;
        ++matrix[expected][got];
        QPair<int, int> &language = byLanguage[mail[QStringLiteral("lang")].toString()];
        ++language.second;
        language.first += got == expected;
        right += got == expected;
        results.emplace_back(answer.sure, got == expected);

        if (got != expected)
        {
            out << "  wrong: " << mail[QStringLiteral("lang")].toString() << ' ' << LABELS[expected] << " -> " << LABELS[got]
                << QStringLiteral(" (%1) ").arg(answer.sure, 0, 'f', 2) << mail[QStringLiteral("subject")].toString() << Qt::endl;
        }
    }

    // The longest mail BreezeMail would show to a model
    LabelInput longest = inputOf(mails.at(0).toObject());

    while (longest.text.size() < 2000)
    {
        longest.text += QStringLiteral(" Potem gremo lahko še na sprehod ob reki in se pogovorimo o načrtih za poletje.");
    }

    LocalModel::Answer longAnswer;
    timer.restart();
    ask(longest, longAnswer);
    const double longSeconds = timer.nsecsElapsed() / 1e9;
    PROCESS_MEMORY_COUNTERS memory = {};
    GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory));
    std::sort(times.begin(), times.end());

    out << "RESULT " << name << " threads " << threads << Qt::endl << "  right " << right << " of " << mails.size();

    for (auto it = byLanguage.constBegin(); it != byLanguage.constEnd(); ++it)
    {
        out << "  " << it.key() << ' ' << it->first << '/' << it->second;
    }

    out << Qt::endl << "  rows expected, columns given: reply message archive newsletter receipt spam" << Qt::endl;

    for (int i = 0; i < LABEL_COUNT; ++i)
    {
        out << "  " << QString::fromLatin1(LABELS[i]).leftJustified(10);

        for (int j = 0; j < LABEL_COUNT; ++j)
        {
            out << QString::number(matrix[i][j]).rightJustified(4);
        }

        out << Qt::endl;
    }

    for (const double limit : { 0.5, 0.6, 0.7, 0.8 })
    {
        int labelled = 0;
        int good = 0;

        for (const auto &result : results)
        {
            labelled += result.first >= limit;
            good += result.first >= limit && result.second;
        }

        out << "  at least " << limit << " sure: " << labelled << ", of these right: " << good << Qt::endl;
    }

    double sureness = 0;

    for (const auto &result : results)
    {
        sureness += result.first;
    }

    out << QStringLiteral("  mean sureness %1 %, calibration error %2").arg(100 * sureness / mails.size(), 0, 'f', 1)
               .arg(calibrationError(results), 0, 'f', 3) << Qt::endl;
    out << QStringLiteral("  letters hold %1 % of the probability").arg(100 * shares / mails.size(), 0, 'f', 1) << Qt::endl;
    out << QStringLiteral("  load %1 s, mail median %2 s, longest %3 s, 2000 characters (%4 tokens) %5 s, peak memory %6 GB")
               .arg(loadSeconds, 0, 'f', 1).arg(times[times.size() / 2], 0, 'f', 3).arg(times.back(), 0, 'f', 3)
               .arg(longAnswer.tokens).arg(longSeconds, 0, 'f', 3).arg(memory.PeakWorkingSetSize / 1073741824.0, 0, 'f', 1) << Qt::endl;

    return 0;
}
