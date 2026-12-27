#include "MailLanguage.h"

#include <QLocale>

#include <windows.h>
#include <elscore.h>
#include <elssrvc.h>

// Shortest text that is examined, in letters: a few words are often taken for another language
static const int MIN_LETTERS = 40;
// Longest text that is examined, in characters
static const int MAX_TEXT = 2000;

QString MailLanguage::nameOf(const QString &text)
{
    const QString part = text.left(MAX_TEXT);
    int letters = 0;

    for (const QChar character : part)
    {
        letters += character.isLetter();
    }

    if (letters < MIN_LETTERS)
    {
        return QString();
    }

    GUID guid = ELS_GUID_LANGUAGE_DETECTION;
    MAPPING_ENUM_OPTIONS options = {};
    options.Size = sizeof(options);
    options.pGuid = &guid;
    MAPPING_SERVICE_INFO *service_ptr = nullptr;
    DWORD count = 0;

    if (FAILED(MappingGetServices(&options, &service_ptr, &count)) || count == 0)
    {
        return QString();
    }

    QString code;
    MAPPING_PROPERTY_BAG bag = {};
    bag.Size = sizeof(bag);

    if (SUCCEEDED(MappingRecognizeText(service_ptr, reinterpret_cast<const wchar_t *>(part.utf16()), static_cast<DWORD>(part.size()), 0, nullptr, &bag)))
    {
        // Codes that end with a zero each, the most probable one first
        if (bag.dwRangesCount > 0 && bag.prgResultRanges[0].pData != nullptr && bag.prgResultRanges[0].dwDataSize > 0)
        {
            code = QString::fromWCharArray(static_cast<const wchar_t *>(bag.prgResultRanges[0].pData));
        }

        MappingFreePropertyBag(&bag);
    }

    MappingFreeServices(service_ptr);

    // Croatian mails are often taken for Serbian
    if (code == QLatin1String("sr-Latn"))
    {
        return QStringLiteral("Croatian or Serbian");
    }

    const QLocale::Language language = QLocale::codeToLanguage(code.section(QLatin1Char('-'), 0, 0));

    return language == QLocale::AnyLanguage || language == QLocale::C ? QString() : QLocale::languageToString(language);
}
