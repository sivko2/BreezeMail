#include "HtmlSanitizer.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QUrlQuery>

// Largest HTML text that is shown, in characters
static const qsizetype MAX_HTML = 4 * 1024 * 1024;
// Pictures of at most this width or height are tracking pixels
static const int PIXEL_SIZE = 3;
// Qt lays out the content of a table twice for every table around it, so the time doubles with every level and
// newsletters with a dozen levels would block BreezeMail for minutes. Largest number of tables in each other:
static const int MAX_TABLES = 4;
// The same for tables that only give their content a width or a background
static const int MAX_WRAPPERS = 2;

// Elements that are kept
static const QSet<QString> &allowedTags()
{
    static const QSet<QString> tags =
    {
        QStringLiteral("a"), QStringLiteral("address"), QStringLiteral("b"), QStringLiteral("big"),
        QStringLiteral("blockquote"), QStringLiteral("br"), QStringLiteral("caption"), QStringLiteral("center"),
        QStringLiteral("cite"), QStringLiteral("code"), QStringLiteral("dd"), QStringLiteral("del"),
        QStringLiteral("div"), QStringLiteral("dl"), QStringLiteral("dt"), QStringLiteral("em"),
        QStringLiteral("font"), QStringLiteral("h1"), QStringLiteral("h2"), QStringLiteral("h3"),
        QStringLiteral("h4"), QStringLiteral("h5"), QStringLiteral("h6"), QStringLiteral("hr"),
        QStringLiteral("i"), QStringLiteral("img"), QStringLiteral("ins"), QStringLiteral("li"),
        QStringLiteral("ol"), QStringLiteral("p"), QStringLiteral("pre"), QStringLiteral("s"),
        QStringLiteral("small"), QStringLiteral("span"), QStringLiteral("strike"), QStringLiteral("strong"),
        QStringLiteral("sub"), QStringLiteral("sup"), QStringLiteral("table"), QStringLiteral("tbody"),
        QStringLiteral("td"), QStringLiteral("tfoot"), QStringLiteral("th"), QStringLiteral("thead"),
        QStringLiteral("tr"), QStringLiteral("tt"), QStringLiteral("u"), QStringLiteral("ul")
    };

    return tags;
}

// Elements that are dropped together with their content
static const QSet<QString> &rawTags()
{
    static const QSet<QString> tags =
    {
        QStringLiteral("script"), QStringLiteral("style"), QStringLiteral("title"), QStringLiteral("iframe"),
        QStringLiteral("object"), QStringLiteral("noframes"), QStringLiteral("template"), QStringLiteral("textarea"),
        QStringLiteral("select"), QStringLiteral("svg"), QStringLiteral("math"), QStringLiteral("xml"),
        QStringLiteral("noembed"), QStringLiteral("audio"), QStringLiteral("video")
    };

    return tags;
}

// Attributes that are kept when their value is simple; addresses are handled separately
static const QSet<QString> &allowedAttributes()
{
    static const QSet<QString> attributes =
    {
        QStringLiteral("align"), QStringLiteral("valign"), QStringLiteral("bgcolor"), QStringLiteral("color"),
        QStringLiteral("width"), QStringLiteral("height"), QStringLiteral("border"), QStringLiteral("cellpadding"),
        QStringLiteral("cellspacing"), QStringLiteral("colspan"), QStringLiteral("rowspan"), QStringLiteral("size"),
        QStringLiteral("face"), QStringLiteral("dir"), QStringLiteral("start"), QStringLiteral("type")
    };

    return attributes;
}

// Style properties that are kept when their value is simple
static const QSet<QString> &allowedStyles()
{
    static const QSet<QString> styles =
    {
        QStringLiteral("color"), QStringLiteral("background-color"), QStringLiteral("font-size"),
        QStringLiteral("font-weight"), QStringLiteral("font-style"), QStringLiteral("font-family"),
        QStringLiteral("text-align"), QStringLiteral("text-decoration"), QStringLiteral("vertical-align"),
        QStringLiteral("margin"), QStringLiteral("margin-top"), QStringLiteral("margin-bottom"),
        QStringLiteral("margin-left"), QStringLiteral("margin-right"), QStringLiteral("padding"),
        QStringLiteral("padding-top"), QStringLiteral("padding-bottom"), QStringLiteral("padding-left"),
        QStringLiteral("padding-right"), QStringLiteral("white-space")
    };

    return styles;
}

/*
 * Decodes the character references that matter in attribute values.
 *
 * Parameters:
 * - value: Attribute value.
 *
 * Returns: Decoded text.
 */
static QString decodeEntities(const QString &value)
{
    if (!value.contains(QLatin1Char('&')))
    {
        return value;
    }

    static const QRegularExpression reference(QStringLiteral("&(#[0-9]{1,7}|#[xX][0-9a-fA-F]{1,6}|amp|lt|gt|quot|apos|nbsp|colon|tab|newline|sol);?"),
                                              QRegularExpression::CaseInsensitiveOption);
    static const QHash<QString, QString> names =
    {
        { QStringLiteral("amp"), QStringLiteral("&") }, { QStringLiteral("lt"), QStringLiteral("<") },
        { QStringLiteral("gt"), QStringLiteral(">") }, { QStringLiteral("quot"), QStringLiteral("\"") },
        { QStringLiteral("apos"), QStringLiteral("'") }, { QStringLiteral("nbsp"), QStringLiteral(" ") },
        { QStringLiteral("colon"), QStringLiteral(":") }, { QStringLiteral("tab"), QStringLiteral("\t") },
        { QStringLiteral("newline"), QStringLiteral("\n") }, { QStringLiteral("sol"), QStringLiteral("/") }
    };
    QString result;
    qsizetype position = 0;
    QRegularExpressionMatchIterator it = reference.globalMatch(value);

    while (it.hasNext())
    {
        const QRegularExpressionMatch match = it.next();
        const QString name = match.captured(1).toLower();
        result += QStringView(value).mid(position, match.capturedStart() - position);
        position = match.capturedEnd();

        if (!name.startsWith(QLatin1Char('#')))
        {
            result += names.value(name);

            continue;
        }

        const char32_t code = name.startsWith(QLatin1String("#x")) ? name.mid(2).toUInt(nullptr, 16) : name.mid(1).toUInt();

        if (code > 0 && code <= 0x10FFFF)
        {
            result += QString::fromUcs4(&code, 1);
        }
    }

    return result + QStringView(value).mid(position);
}

/*
 * Reads the attributes of a tag.
 *
 * Parameters:
 * - text: Text between the tag name and the closing bracket.
 *
 * Returns: Decoded values by lower case name; the first of equal names wins.
 */
static QHash<QString, QString> parseAttributes(const QString &text)
{
    static const QRegularExpression attribute(QStringLiteral("([^\\s=/\"'>]+)(?:\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s\"'>]+)))?"));
    QHash<QString, QString> result;
    QRegularExpressionMatchIterator it = attribute.globalMatch(text);

    while (it.hasNext())
    {
        const QRegularExpressionMatch match = it.next();
        const QString name = match.captured(1).toLower();

        if (!result.contains(name))
        {
            result.insert(name, decodeEntities(match.captured(2) + match.captured(3) + match.captured(4)));
        }
    }

    return result;
}

/*
 * Keeps the harmless part of a style attribute.
 *
 * Parameters:
 * - style: Style attribute.
 * - hidden_ptr: Receives true when the element is invisible.
 *
 * Returns: Clean style.
 */
static QString cleanStyle(const QString &style, bool *hidden_ptr)
{
    // No brackets with addresses, escapes, comments or at-rules: only words, numbers and colours
    static const QRegularExpression simple(QStringLiteral("\\A[\\w\\s#%.,'()-]+\\z"));
    static const QRegularExpression function(QStringLiteral("(\\w+)\\s*\\("));
    QStringList kept;
    const QStringList declarations = style.split(QLatin1Char(';'));

    for (const QString &declaration : declarations)
    {
        const qsizetype colon = declaration.indexOf(QLatin1Char(':'));
        QString name = declaration.left(colon).trimmed().toLower();
        QString value = declaration.mid(colon + 1).trimmed();
        value.remove(QStringLiteral("!important"), Qt::CaseInsensitive);
        value.replace(QLatin1Char('"'), QLatin1Char('\''));

        if (colon < 0 || !simple.match(value).hasMatch())
        {
            continue;
        }

        if ((name == QLatin1String("display") && value.trimmed().compare(QLatin1String("none"), Qt::CaseInsensitive) == 0)
            || (name == QLatin1String("visibility") && value.trimmed().compare(QLatin1String("hidden"), Qt::CaseInsensitive) == 0))
        {
            *hidden_ptr = true;
        }

        // A plain colour is often given with the short form
        if (name == QLatin1String("background") && !value.contains(QLatin1Char(' ')))
        {
            name = QStringLiteral("background-color");
        }

        const QRegularExpressionMatch call = function.match(value);
        const bool colour = !call.hasMatch() || call.captured(1).startsWith(QLatin1String("rgb"), Qt::CaseInsensitive);

        if (allowedStyles().contains(name) && colour)
        {
            kept.append(name + QLatin1Char(':') + value.trimmed());
        }
    }

    return kept.join(QLatin1Char(';'));
}

/*
 * Reads a size attribute or style in pixels.
 *
 * Parameters:
 * - attributes: Attributes of the element.
 * - name: "width" or "height".
 *
 * Returns: Size, -1 when it is not given.
 */
static double pixelSize(const QHash<QString, QString> &attributes, const QString &name)
{
    const QRegularExpression inStyle(QStringLiteral("(?:^|;)\\s*(?:max-)?%1\\s*:\\s*([0-9.]+)\\s*(px)?\\s*(?:!important)?\\s*(?:;|$)").arg(name),
                                     QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression number(QStringLiteral("^\\s*([0-9.]+)\\s*(px)?\\s*$"));
    const QRegularExpressionMatch direct = number.match(attributes.value(name));

    if (direct.hasMatch())
    {
        return direct.captured(1).toDouble();
    }

    const QRegularExpressionMatch styled = inStyle.match(attributes.value(QStringLiteral("style")));

    return styled.hasMatch() ? styled.captured(1).toDouble() : -1;
}

/*
 * Handles a picture.
 *
 * Parameters:
 * - attributes: Attributes of the element.
 * - options: Picture handling.
 * - result: Receives left out pictures and trackers.
 *
 * Returns: HTML for the picture, or its description.
 */
static QString imageTag(const QHash<QString, QString> &attributes, const SanitizerOptions &options, SanitizedHtml &result)
{
    QString source = attributes.value(QStringLiteral("src")).trimmed();
    const QString description = attributes.value(QStringLiteral("alt")).simplified();
    const double width = pixelSize(attributes, QStringLiteral("width"));
    const double height = pixelSize(attributes, QStringLiteral("height"));
    QString image;

    if (source.startsWith(QLatin1String("cid:"), Qt::CaseInsensitive) || source.startsWith(QLatin1String("data:"), Qt::CaseInsensitive))
    {
        image = options.embeddedImage ? options.embeddedImage(source) : QString();
    }
    else
    {
        // Addresses without scheme are taken as https too
        if (source.startsWith(QLatin1String("//")))
        {
            source.prepend(QStringLiteral("https:"));
        }

        QUrl url(source);

        if ((url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http")) || url.host().isEmpty())
        {
            return description.toHtmlEscaped();
        }

        // A tracking pixel is never loaded, whoever sends it
        if ((width >= 0 && width <= PIXEL_SIZE) || (height >= 0 && height <= PIXEL_SIZE)
            || (options.isTracker && options.isTracker(url.host())))
        {
            ++result.trackers;

            return QString();
        }

        if (url.scheme() == QLatin1String("http"))
        {
            url.setScheme(QStringLiteral("https"));
            url.setPort(-1);
        }

        const QString address = url.toString(QUrl::FullyEncoded);
        image = options.loadedImage ? options.loadedImage(address) : QString();

        if (image.isEmpty() && !result.remoteImages.contains(address))
        {
            result.remoteImages.append(address);
        }
    }

    if (image.isEmpty())
    {
        return description.isEmpty() ? QString() : QStringLiteral("<i>[%1]</i>").arg(description.toHtmlEscaped());
    }

    QString tag = QStringLiteral("<img src=\"%1\"").arg(image.toHtmlEscaped());

    if (width > 0)
    {
        tag += QStringLiteral(" width=\"%1\"").arg(qMin(4000, qRound(width)));
    }

    if (height > 0)
    {
        tag += QStringLiteral(" height=\"%1\"").arg(qMin(4000, qRound(height)));
    }

    return tag + QLatin1Char('>');
}

/*
 * Finds the end of a tag, honouring quotes.
 *
 * Parameters:
 * - html: Document.
 * - start: Position after the opening bracket.
 *
 * Returns: Position of the closing bracket, -1 when the tag is not closed.
 */
static qsizetype tagEnd(const QString &html, qsizetype start)
{
    QChar quote;

    for (qsizetype i = start; i < html.size(); ++i)
    {
        const QChar character = html.at(i);

        if (!quote.isNull())
        {
            if (character == quote)
            {
                quote = QChar();
            }
        }
        else if ((character == QLatin1Char('"') || character == QLatin1Char('\'')) && html.at(i - 1) == QLatin1Char('='))
        {
            quote = character;
        }
        else if (character == QLatin1Char('>'))
        {
            return i;
        }
    }

    // A missing quote must not swallow the rest of the mail
    return quote.isNull() ? -1 : html.indexOf(QLatin1Char('>'), start);
}

/*
 * Cleans HTML text.
 *
 * Parameters:
 * - source: HTML text.
 * - options: Picture handling.
 * - dropHidden: True to leave invisible elements out.
 * - complete_ptr: Receives false when an invisible element was never closed.
 *
 * Returns: Safe HTML and what was left out.
 */
static SanitizedHtml sanitizePass(const QString &source, const SanitizerOptions &options, bool dropHidden, bool *complete_ptr)
{
    static const QRegularExpression simpleValue(QStringLiteral("\\A[\\w\\s#%.,+-]*\\z"));
    static const QRegularExpression tagName(QStringLiteral("\\A/?([a-zA-Z][a-zA-Z0-9:]*)"));
    SanitizedHtml result;
    QString &out = result.html;
    out.reserve(source.size());
    // Invisible element being skipped and how often it is nested in itself
    QString hiddenTag;
    int hiddenDepth = 0;
    // A paragraph ended and nothing but spaces followed. Qt would put a picture there into the ended paragraph
    bool blockEnded = false;
    qsizetype position = 0;

    while (position < source.size())
    {
        const qsizetype open = source.indexOf(QLatin1Char('<'), position);
        const qsizetype textEnd = open < 0 ? source.size() : open;

        if (hiddenDepth == 0)
        {
            // Character references stay as they are; a stray bracket cannot occur in this range except ">"
            blockEnded = blockEnded && QStringView(source).mid(position, textEnd - position).trimmed().isEmpty();
            out += QStringView(source).mid(position, textEnd - position).toString().replace(QLatin1Char('>'), QStringLiteral("&gt;"));
        }

        if (open < 0)
        {
            break;
        }

        if (QStringView(source).mid(open).startsWith(QLatin1String("<!--")))
        {
            const qsizetype close = source.indexOf(QLatin1String("-->"), open + 4);
            position = close < 0 ? source.size() : close + 3;

            continue;
        }

        const QChar next = open + 1 < source.size() ? source.at(open + 1) : QChar();

        if (next == QLatin1Char('!') || next == QLatin1Char('?'))
        {
            const qsizetype close = source.indexOf(QLatin1Char('>'), open);
            position = close < 0 ? source.size() : close + 1;

            continue;
        }

        const QRegularExpressionMatch nameMatch = tagName.match(QStringView(source).mid(open + 1, 40));

        if (!nameMatch.hasMatch())
        {
            if (hiddenDepth == 0)
            {
                out += QStringLiteral("&lt;");
            }

            position = open + 1;

            continue;
        }

        const qsizetype close = tagEnd(source, open + 1);

        if (close < 0)
        {
            break;
        }

        const QString name = nameMatch.captured(1).toLower();
        const bool closing = next == QLatin1Char('/');
        const qsizetype attributesStart = open + 1 + nameMatch.capturedLength();
        const QString attributesText = source.mid(attributesStart, qMax<qsizetype>(0, close - attributesStart));
        position = close + 1;

        if (!closing && rawTags().contains(name) && !attributesText.endsWith(QLatin1Char('/')))
        {
            const qsizetype end = source.indexOf(QStringLiteral("</") + name, position, Qt::CaseInsensitive);
            const qsizetype endClose = end < 0 ? -1 : source.indexOf(QLatin1Char('>'), end);
            position = endClose < 0 ? source.size() : endClose + 1;

            continue;
        }

        if (hiddenDepth > 0)
        {
            if (name == hiddenTag)
            {
                hiddenDepth += closing ? -1 : 1;
            }

            continue;
        }

        if (!allowedTags().contains(name))
        {
            continue;
        }

        if (closing)
        {
            out += QStringLiteral("</%1>").arg(name);
            blockEnded = blockEnded || name == QLatin1String("p") || name == QLatin1String("ul") || name == QLatin1String("ol")
                || (name.size() == 2 && name.at(0) == QLatin1Char('h') && name.at(1).isDigit());

            continue;
        }

        const QHash<QString, QString> attributes = parseAttributes(attributesText);

        if (name == QLatin1String("img"))
        {
            const QString image = imageTag(attributes, options, result);

            // An invisible character starts the new paragraph
            if (blockEnded && !image.isEmpty())
            {
                out += QStringLiteral("&#8203;");
                blockEnded = false;
            }

            out += image;

            continue;
        }

        bool hidden = attributes.contains(QStringLiteral("hidden"));
        const QString style = cleanStyle(attributes.value(QStringLiteral("style")), &hidden);
        const bool empty = name == QLatin1String("br") || name == QLatin1String("hr");

        if (hidden && dropHidden && !empty)
        {
            hiddenTag = name;
            hiddenDepth = 1;

            continue;
        }

        out += QLatin1Char('<') + name;

        for (auto it = attributes.constBegin(); it != attributes.constEnd(); ++it)
        {
            if (allowedAttributes().contains(it.key()) && simpleValue.match(it.value()).hasMatch())
            {
                out += QStringLiteral(" %1=\"%2\"").arg(it.key(), it.value().toHtmlEscaped());
            }
        }

        if (!style.isEmpty())
        {
            out += QStringLiteral(" style=\"%1\"").arg(style.toHtmlEscaped());
        }

        if (name == QLatin1String("a"))
        {
            const QString link = HtmlSanitizer::cleanLink(attributes.value(QStringLiteral("href")));

            if (!link.isEmpty())
            {
                out += QStringLiteral(" href=\"%1\"").arg(link.toHtmlEscaped());
            }
        }

        out += QLatin1Char('>');
    }

    *complete_ptr = hiddenDepth == 0;

    return result;
}

// Table of a cleaned mail
struct TableInfo
{
    // Table around it, -1 when there is none
    qsizetype parent = -1;
    // Largest number of cells in a row
    int columns = 0;
    // Cells in the current row
    int cells = 0;
    // Width in pixels, 0 when it is not given
    int width = 0;
    // Another table is inside
    bool wrapper = false;
    // Stays a table
    bool kept = false;
    // Number of kept tables down to this one
    int depth = 0;
    // Width of the nearest kept table with a width
    int nearestWidth = 0;
    // Background of the table or of its only column, empty when it has none
    QString background;
    // Background behind its content
    QString visibleBackground;
    // A cell that became a block is open
    bool cellOpen = false;
    // Style of the current row, for its cells
    QString rowStyle;
    // Backgrounds of the table, row and cell when they became blocks, for the tables inside
    QString tableShade;
    QString rowShade;
    QString cellShade;
};

/*
 * Reads an attribute of a cleaned tag.
 *
 * Parameters:
 * - tag: Tag written by sanitizePass.
 * - name: Attribute.
 *
 * Returns: Value, still escaped.
 */
static QString attributeOf(const QString &tag, const QString &name)
{
    const QString start = QLatin1Char(' ') + name + QStringLiteral("=\"");
    const qsizetype from = tag.indexOf(start);

    return from < 0 ? QString() : tag.mid(from + start.size(), tag.indexOf(QLatin1Char('"'), from + start.size()) - from - start.size());
}

/*
 * Reads the background of a table, row or cell.
 *
 * Parameters:
 * - tag: Tag written by sanitizePass.
 * - other: Background when it has none.
 *
 * Returns: Colour, still escaped.
 */
static QString backgroundOf(const QString &tag, const QString &other)
{
    const QStringList styles = attributeOf(tag, QStringLiteral("style")).split(QLatin1Char(';'));

    for (const QString &style : styles)
    {
        if (style.startsWith(QLatin1String("background-color:")))
        {
            return style.mid(style.indexOf(QLatin1Char(':')) + 1);
        }
    }

    const QString colour = attributeOf(tag, QStringLiteral("bgcolor"));

    return colour.isEmpty() ? other : colour;
}

/*
 * Reads the look of a table, row or cell that becomes a block. The background is left out:
 * Qt would paint the one of a block with tables over its neighbours too.
 *
 * Parameters:
 * - tag: Tag written by sanitizePass.
 *
 * Returns: Style, still escaped.
 */
static QString blockStyle(const QString &tag)
{
    const QString align = attributeOf(tag, QStringLiteral("align"));
    const QStringList styles = attributeOf(tag, QStringLiteral("style")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QString result;

    // For a table it is the place of the table, not of its text
    if (!align.isEmpty() && !tag.startsWith(QLatin1String("<table")))
    {
        result += QStringLiteral("text-align:%1;").arg(align);
    }

    for (const QString &style : styles)
    {
        if (!style.startsWith(QLatin1String("background-color:")))
        {
            result += style + QLatin1Char(';');
        }
    }

    return result;
}

/*
 * Turns tables that only wrap other content, and tables that are nested too deeply, into blocks.
 *
 * Parameters:
 * - html: HTML written by sanitizePass: no brackets outside of tags.
 *
 * Returns: HTML that Qt can lay out quickly.
 */
static QString flattenTables(const QString &html)
{
    static const QSet<QString> parts =
    {
        QStringLiteral("table"), QStringLiteral("tr"), QStringLiteral("td"), QStringLiteral("th"), QStringLiteral("tbody"),
        QStringLiteral("thead"), QStringLiteral("tfoot"), QStringLiteral("caption")
    };

    // Calls a function with the position, end and name ("/" first when it closes) of every tag of a table
    const auto forEachTag = [&html](const std::function<void(qsizetype, qsizetype, const QString &)> &visit)
    {
        for (qsizetype open = html.indexOf(QLatin1Char('<')); open >= 0; open = html.indexOf(QLatin1Char('<'), open + 1))
        {
            const qsizetype close = html.indexOf(QLatin1Char('>'), open);

            if (close < 0)
            {
                return;
            }

            qsizetype nameEnd = open + 1;

            while (nameEnd < close && html.at(nameEnd) != QLatin1Char(' '))
            {
                ++nameEnd;
            }

            const QString name = html.mid(open + 1, nameEnd - open - 1);

            if (parts.contains(name.startsWith(QLatin1Char('/')) ? name.mid(1) : name))
            {
                visit(open, close + 1, name);
            }
        }
    };

    // First the shape of all tables, in the order of their beginning
    QList<TableInfo> tables;
    qsizetype current = -1;
    forEachTag([&](qsizetype open, qsizetype end, const QString &name)
    {
        if (name == QLatin1String("table"))
        {
            TableInfo table;
            table.parent = current;
            table.width = attributeOf(html.mid(open, end - open), QStringLiteral("width")).toInt();
            table.background = backgroundOf(html.mid(open, end - open), QString());

            if (current >= 0)
            {
                tables[current].wrapper = true;
            }

            current = tables.size();
            tables.append(table);
        }
        else if (current < 0)
        {
            return;
        }
        else if (name == QLatin1String("/table"))
        {
            current = tables.at(current).parent;
        }
        else if (name == QLatin1String("tr"))
        {
            tables[current].cells = 0;
            tables[current].background = backgroundOf(html.mid(open, end - open), tables.at(current).background);
        }
        else if (name == QLatin1String("td") || name == QLatin1String("th"))
        {
            TableInfo &table = tables[current];
            table.columns = qMax(table.columns, ++table.cells);
            table.background = backgroundOf(html.mid(open, end - open), table.background);
        }
    });

    if (tables.isEmpty())
    {
        return html;
    }

    for (TableInfo &table : tables)
    {
        const int depth = table.parent < 0 ? 0 : tables.at(table.parent).depth;
        const int nearestWidth = table.parent < 0 ? 0 : tables.at(table.parent).nearestWidth;
        const QString behind = table.parent < 0 ? QString() : tables.at(table.parent).visibleBackground;
        const bool needed = (table.width > 0 && table.width != nearestWidth) || (!table.background.isEmpty() && table.background != behind);
        table.visibleBackground = table.background.isEmpty() ? behind : table.background;
        table.kept = table.wrapper && table.columns < 2
            ? needed && depth < MAX_WRAPPERS
            : table.columns > 0 && depth < MAX_TABLES;
        table.depth = depth + (table.kept ? 1 : 0);
        table.nearestWidth = table.kept && table.width > 0 ? table.width : nearestWidth;
    }

    // Then the text with blocks instead of the other tables
    QString out;
    out.reserve(html.size());
    qsizetype copied = 0;
    qsizetype next = 0;
    current = -1;
    const auto block = [&out](const QString &style)
    {
        out += style.isEmpty() ? QStringLiteral("<div>") : QStringLiteral("<div style=\"%1\">").arg(style);
    };
    const auto closeCell = [&out](TableInfo &table)
    {
        if (table.cellOpen)
        {
            out += QStringLiteral("</div>");
            table.cellOpen = false;
        }
    };
    forEachTag([&](qsizetype open, qsizetype end, const QString &name)
    {
        out += QStringView(html).mid(copied, open - copied);
        copied = end;
        QString tag = html.mid(open, end - open);

        if (name == QLatin1String("table"))
        {
            current = next++;
            TableInfo &table = tables[current];
            const QString shade = table.parent < 0 ? QString() : tables.at(table.parent).cellShade;

            if (!table.kept)
            {
                table.tableShade = table.rowShade = table.cellShade = backgroundOf(tag, shade);
            }
            else if (!shade.isEmpty() && backgroundOf(tag, QString()).isEmpty())
            {
                // Gets the background of the blocks around it
                const QString style = attributeOf(tag, QStringLiteral("style"));
                tag.remove(QStringLiteral(" style=\"%1\"").arg(style));
                tag.insert(6, QStringLiteral(" style=\"background-color:%1;%2\"").arg(shade, style));
            }
        }

        if (current < 0 || tables.at(current).kept)
        {
            out += tag;
        }
        else if (name == QLatin1String("table"))
        {
            block(blockStyle(tag));
        }
        else
        {
            TableInfo &table = tables[current];

            if (name != QLatin1String("/thead") && name != QLatin1String("/tbody") && name != QLatin1String("/tfoot"))
            {
                closeCell(table);
            }

            if (name == QLatin1String("tr"))
            {
                table.rowStyle = blockStyle(tag);
                table.rowShade = backgroundOf(tag, table.tableShade);
            }
            else if (name == QLatin1String("td") || name == QLatin1String("th") || name == QLatin1String("caption"))
            {
                table.cellShade = backgroundOf(tag, table.rowShade);
                // Below the last level there are no tables inside that could carry it
                const bool last = table.depth >= MAX_TABLES && !table.cellShade.isEmpty();
                block((last ? QStringLiteral("background-color:%1;").arg(table.cellShade) : QString()) + table.rowStyle + blockStyle(tag));
                table.cellOpen = true;
            }
            else if (name == QLatin1String("/table"))
            {
                out += QStringLiteral("</div>");
            }
        }

        if (name == QLatin1String("/table") && current >= 0)
        {
            current = tables.at(current).parent;
        }
    });

    return out + QStringView(html).mid(copied);
}

SanitizedHtml HtmlSanitizer::sanitize(const QString &html, const SanitizerOptions &options)
{
    QString source = html.left(MAX_HTML);
    source.remove(QChar(0));
    bool complete = true;
    SanitizedHtml result = sanitizePass(source, options, true, &complete);

    // An invisible element that is never closed would hide the rest of the mail
    if (!complete)
    {
        result = sanitizePass(source, options, false, &complete);
    }

    result.html = flattenTables(result.html);

    return result;
}

QString HtmlSanitizer::fromPlainText(const QString &text)
{
    static const QRegularExpression address(QStringLiteral("https?://[^\\s<>\"]+"), QRegularExpression::CaseInsensitiveOption);
    QString result;
    qsizetype position = 0;
    const QString source = text.left(MAX_HTML);
    QRegularExpressionMatchIterator it = address.globalMatch(source);

    while (it.hasNext())
    {
        const QRegularExpressionMatch match = it.next();
        QString shown = match.captured();

        // Punctuation after an address belongs to the sentence
        while (!shown.isEmpty() && QStringLiteral(".,;:!?)]}'").contains(shown.back()))
        {
            shown.chop(1);
        }

        const QString link = cleanLink(shown);
        result += source.mid(position, match.capturedStart() - position).toHtmlEscaped();
        result += link.isEmpty() ? shown.toHtmlEscaped()
                                 : QStringLiteral("<a href=\"%1\">%2</a>").arg(link.toHtmlEscaped(), shown.toHtmlEscaped());
        position = match.capturedStart() + shown.size();
    }

    result += source.mid(position).toHtmlEscaped();

    return QStringLiteral("<div style=\"white-space:pre-wrap\">%1</div>").arg(result.replace(QLatin1Char('\n'), QStringLiteral("<br>")));
}

QString HtmlSanitizer::toPlainText(const QString &html)
{
    QString text = QTextDocumentFragment::fromHtml(sanitize(html, SanitizerOptions()).html).toPlainText();
    text.replace(QChar::Nbsp, QLatin1Char(' ')).remove(QChar::ObjectReplacementCharacter).remove(QChar(0x200B));

    static const QRegularExpression gaps(QStringLiteral("\\n[ \\t]*(\\n[ \\t]*)+"));

    return text.replace(gaps, QStringLiteral("\n\n")).trimmed();
}

QString HtmlSanitizer::cleanLink(const QString &link)
{
    static const QSet<QString> tracking =
    {
        QStringLiteral("fbclid"), QStringLiteral("gclid"), QStringLiteral("dclid"), QStringLiteral("msclkid"),
        QStringLiteral("mc_eid"), QStringLiteral("mc_cid"), QStringLiteral("_hsenc"), QStringLiteral("_hsmi"),
        QStringLiteral("mkt_tok"), QStringLiteral("igshid"), QStringLiteral("vero_id"), QStringLiteral("yclid")
    };
    QUrl url(link.trimmed(), QUrl::TolerantMode);

    if (!url.isValid())
    {
        return QString();
    }

    if (url.scheme() == QLatin1String("mailto"))
    {
        return url.toString(QUrl::FullyEncoded);
    }

    if (url.scheme() == QLatin1String("http"))
    {
        url.setScheme(QStringLiteral("https"));

        if (url.port() == 80)
        {
            url.setPort(-1);
        }
    }

    if (url.scheme() != QLatin1String("https") || url.host().isEmpty())
    {
        return QString();
    }

    // "https://bank.com@evil.com" is only good for deceiving
    url.setUserInfo(QString());

    if (url.hasQuery())
    {
        const QUrlQuery query(url);
        const QList<QPair<QString, QString>> items = query.queryItems(QUrl::FullyEncoded);
        QUrlQuery clean;
        bool changed = false;

        for (const QPair<QString, QString> &item : items)
        {
            const QString name = item.first.toLower();

            if (name.startsWith(QLatin1String("utm_")) || tracking.contains(name))
            {
                changed = true;
            }
            else
            {
                clean.addQueryItem(item.first, item.second);
            }
        }

        // An untouched query keeps its exact spelling
        if (changed)
        {
            url.setQuery(clean.isEmpty() ? QString() : clean.query(QUrl::FullyEncoded));
        }
    }

    return url.toString(QUrl::FullyEncoded);
}
