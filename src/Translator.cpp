#include "Translator.h"

#include "Settings.h"

#include <QCoreApplication>
#include <QLocale>

// Language of the interface
struct Language
{
    // Code in ISO 639-1
    const char *code_ptr;
    // Name in the language itself (UTF-8)
    const char *name_ptr;
};

// Official languages of the European Union, sorted by code
static const Language LANGUAGES[] =
{
    { "bg", "Български" },
    { "cs", "Čeština" },
    { "da", "Dansk" },
    { "de", "Deutsch" },
    { "el", "Ελληνικά" },
    { "en", "English" },
    { "es", "Español" },
    { "et", "Eesti" },
    { "fi", "Suomi" },
    { "fr", "Français" },
    { "ga", "Gaeilge" },
    { "hr", "Hrvatski" },
    { "hu", "Magyar" },
    { "it", "Italiano" },
    { "lt", "Lietuvių" },
    { "lv", "Latviešu" },
    { "mt", "Malti" },
    { "nl", "Nederlands" },
    { "pl", "Polski" },
    { "pt", "Português" },
    { "ro", "Română" },
    { "sk", "Slovenčina" },
    { "sl", "Slovenščina" },
    { "sv", "Svenska" }
};

// Language of the source texts, used when Windows speaks a language that is not in the list
static const char *const FALLBACK = "en";

// Menu of the text fields: Qt has these texts only in some languages, so BreezeMail brings its own
[[maybe_unused]] static const char *const FIELD_MENU[] =
{
    QT_TRANSLATE_NOOP("CopyAction", "Copy"),
    QT_TRANSLATE_NOOP("CutAction", "Cut"),
    QT_TRANSLATE_NOOP("DeleteAction", "Delete"),
    QT_TRANSLATE_NOOP("PasteAction", "Paste"),
    QT_TRANSLATE_NOOP("RedoAction", "Redo"),
    QT_TRANSLATE_NOOP("SelectAllAction", "Select All"),
    QT_TRANSLATE_NOOP("UndoAction", "Undo")
};

Translator::Translator(Settings *settings_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
{
    use(settings_ptr->language());
    connect(settings_ptr, &Settings::languageChosen, this, [this, settings_ptr]()
    {
        use(settings_ptr->language());
    });
}

QStringList Translator::codes()
{
    QStringList result;

    for (const Language &language : LANGUAGES)
    {
        result.append(QString::fromLatin1(language.code_ptr));
    }

    return result;
}

QStringList Translator::names()
{
    QStringList result;

    for (const Language &language : LANGUAGES)
    {
        result.append(QString::fromUtf8(language.name_ptr));
    }

    return result;
}

QString Translator::supported(const QString &name)
{
    const QString code = name.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('_'), 0, 0).toLower();

    return codes().contains(code) ? code : QString::fromLatin1(FALLBACK);
}

QString Translator::systemLanguage()
{
    // Only the display language counts, not the other languages the user prefers
    return supported(QLocale::system().uiLanguages().value(0));
}

void Translator::use(const QString &code)
{
    // Dates and sizes follow the language too. The protocols use their own fixed formats
    QLocale::setDefault(QLocale(code));
    QCoreApplication::removeTranslator(&m_texts);
    QCoreApplication::removeTranslator(&m_qtBase);

    if (m_qtBase.load(QStringLiteral(":/i18n/qtbase_%1.qm").arg(code)))
    {
        QCoreApplication::installTranslator(&m_qtBase);
    }

    // English has a file too: it holds the forms for one and many
    if (m_texts.load(QStringLiteral(":/i18n/breezemail_%1.qm").arg(code)))
    {
        QCoreApplication::installTranslator(&m_texts);
    }
}
