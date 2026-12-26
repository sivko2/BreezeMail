#pragma once

#include <QString>
#include <QStringList>

#include <functional>

// What happens with the pictures of a mail
struct SanitizerOptions
{
    // Gives the image:// address of an embedded picture (cid: identifier or data: address), empty when there is none
    std::function<QString(const QString &source)> embeddedImage;
    // Gives the image:// address of a remote picture that was already loaded, empty when it was not
    std::function<QString(const QString &url)> loadedImage;
    // Tells whether a host belongs to a tracker
    std::function<bool(const QString &host)> isTracker;
};

// Result of cleaning the HTML text of a mail
struct SanitizedHtml
{
    // Safe HTML for a Qt rich text item
    QString html;
    // Remote pictures (https) that were left out and may be loaded when the user wants it
    QStringList remoteImages;
    // Number of tracking pixels and pictures of trackers that were removed
    int trackers = 0;
};

// Turns the HTML text of a mail into harmless HTML. Only listed elements, attributes and
// styles are kept; everything else (scripts, forms, frames, style sheets, addresses in
// styles) is dropped, so showing a mail never causes a network request or file access.
class HtmlSanitizer
{
public:
    /*
     * Cleans HTML text.
     *
     * Parameters:
     * - html: HTML text of a mail.
     * - options: Picture handling.
     *
     * Returns: Safe HTML and what was left out.
     */
    static SanitizedHtml sanitize(const QString &html, const SanitizerOptions &options);

    /*
     * Turns plain text into HTML with clickable https addresses.
     *
     * Parameters:
     * - text: Plain text.
     *
     * Returns: Safe HTML.
     */
    static QString fromPlainText(const QString &text);

    /*
     * Extracts the text of HTML, for quoting in a reply.
     *
     * Parameters:
     * - html: HTML text.
     *
     * Returns: Plain text.
     */
    static QString toPlainText(const QString &html);

    /*
     * Checks and cleans the address of a link: http becomes https and tracking parameters
     * are removed.
     *
     * Parameters:
     * - link: Address found in a mail.
     *
     * Returns: https or mailto address, empty when the link must not be opened.
     */
    static QString cleanLink(const QString &link);
};
