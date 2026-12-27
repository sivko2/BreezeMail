#pragma once

#include <QString>

// Finds out in which language a mail is written, with the language detection of Windows. It
// works on this computer only: the text goes nowhere.
namespace MailLanguage
{
    /*
     * Names the language of a text.
     *
     * Parameters:
     * - text: Plain text.
     *
     * Returns: English name such as "German"; empty when the text is too short to be sure enough or its language is not known.
     */
    QString nameOf(const QString &text);
}
