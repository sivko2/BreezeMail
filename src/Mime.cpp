#include "Mime.h"

#include "SecureMemory.h"

#include <QHash>
#include <QLocale>
#include <QMap>
#include <QRegularExpression>
#include <QStringDecoder>

#include <windows.h>

// Deepest nesting of multipart containers that is followed
static const int MAX_DEPTH = 12;
// Largest number of parts read from one mail
static const int MAX_PARTS = 500;
// Longest line of a mail body written without encoding
static const int MAX_PLAIN_LINE = 900;

// Header field: lower case name and unfolded value
struct HeaderField
{
    // Name in lower case
    QByteArray name;
    // Value without line breaks
    QByteArray value;
};

// Header value with parameters, e.g. Content-Type
struct ParameterValue
{
    // Value before the first semicolon, lower case
    QByteArray value;
    // Parameters by lower case name
    QHash<QByteArray, QString> parameters;
};

/*
 * Removes control characters, which could forge lines or hide text.
 *
 * Parameters:
 * - text: Text.
 *
 * Returns: Clean text on one line.
 */
static QString cleanLine(const QString &text)
{
    QString result;
    result.reserve(text.size());

    for (const QChar character : text)
    {
        const char16_t code = character.unicode();
        // Characters that reverse the reading direction can disguise file names and addresses
        const bool direction = (code >= 0x202A && code <= 0x202E) || (code >= 0x2066 && code <= 0x2069);

        if (code < 0x20 || code == 0x7F)
        {
            result.append(QLatin1Char(' '));
        }
        else if (!direction)
        {
            result.append(character);
        }
    }

    return result.trimmed();
}

/*
 * Finds the end of the header block.
 *
 * Parameters:
 * - raw: Mail or part.
 * - bodyStart_ptr: Receives the position of the body.
 *
 * Returns: Length of the header block.
 */
static qsizetype headerLength(const QByteArray &raw, qsizetype *bodyStart_ptr)
{
    // A part may start with an empty line: it has no headers
    if (raw.startsWith("\r\n") || raw.startsWith('\n'))
    {
        *bodyStart_ptr = raw.startsWith('\n') ? 1 : 2;

        return 0;
    }

    const qsizetype crlf = raw.indexOf("\r\n\r\n");
    const qsizetype lf = raw.indexOf("\n\n");

    if (crlf >= 0 && (lf < 0 || crlf < lf))
    {
        *bodyStart_ptr = crlf + 4;

        return crlf;
    }

    if (lf >= 0)
    {
        *bodyStart_ptr = lf + 2;

        return lf;
    }

    *bodyStart_ptr = raw.size();

    return raw.size();
}

/*
 * Splits a header block into unfolded fields.
 *
 * Parameters:
 * - block: Header block.
 *
 * Returns: Fields in their order.
 */
static QList<HeaderField> splitHeaders(const QByteArray &block)
{
    QList<HeaderField> fields;
    const QList<QByteArray> lines = block.split('\n');

    for (QByteArray line : lines)
    {
        if (line.endsWith('\r'))
        {
            line.chop(1);
        }

        if (line.isEmpty())
        {
            continue;
        }

        if ((line.at(0) == ' ' || line.at(0) == '\t') && !fields.isEmpty())
        {
            fields.last().value += ' ' + line.trimmed();

            continue;
        }

        const qsizetype colon = line.indexOf(':');

        if (colon > 0)
        {
            fields.append({ line.left(colon).trimmed().toLower(), line.mid(colon + 1).trimmed() });
        }
    }

    return fields;
}

/*
 * Finds a header value.
 *
 * Parameters:
 * - fields: Header fields.
 * - name_ptr: Lower case name.
 *
 * Returns: First value or empty.
 */
static QByteArray headerValue(const QList<HeaderField> &fields, const char *name_ptr)
{
    for (const HeaderField &field : fields)
    {
        if (field.name == name_ptr)
        {
            return field.value;
        }
    }

    return QByteArray();
}

/*
 * Decodes quoted-printable data.
 *
 * Parameters:
 * - data: Encoded data.
 * - header: True for encoded words, where "_" is a space.
 *
 * Returns: Decoded data.
 */
static QByteArray decodeQuotedPrintable(const QByteArray &data, bool header)
{
    QByteArray result;
    result.reserve(data.size());
    qsizetype i = 0;

    while (i < data.size())
    {
        const char character = data.at(i);

        if (character == '_' && header)
        {
            result.append(' ');
            ++i;
        }
        else if (character == '=')
        {
            // Soft line break, possibly with spaces before the end of the line
            qsizetype end = i + 1;

            while (end < data.size() && (data.at(end) == ' ' || data.at(end) == '\t' || data.at(end) == '\r'))
            {
                ++end;
            }

            if (end >= data.size() || data.at(end) == '\n')
            {
                i = end + 1;

                continue;
            }

            bool ok = false;
            const int value = data.mid(i + 1, 2).toInt(&ok, 16);

            if (ok && i + 2 < data.size())
            {
                result.append(static_cast<char>(value));
                i += 3;
            }
            else
            {
                result.append('=');
                ++i;
            }
        }
        else
        {
            result.append(character);
            ++i;
        }
    }

    return result;
}

/*
 * Finds the Windows code page of a character set.
 *
 * Parameters:
 * - charset: Lower case name.
 *
 * Returns: Code page, 0 when unknown.
 */
static UINT codePage(const QByteArray &charset)
{
    static const QHash<QByteArray, UINT> pages =
    {
        { "koi8-r", 20866 }, { "koi8-u", 21866 }, { "iso-2022-jp", 50220 }, { "shift_jis", 932 },
        { "shift-jis", 932 }, { "sjis", 932 }, { "euc-jp", 20932 }, { "gb2312", 936 }, { "gbk", 936 },
        { "gb18030", 54936 }, { "big5", 950 }, { "euc-kr", 949 }, { "ks_c_5601-1987", 949 },
        { "tis-620", 874 }, { "macintosh", 10000 }, { "iso-8859-1", 1252 }, { "latin1", 1252 }
    };

    if (pages.contains(charset))
    {
        return pages.value(charset);
    }

    if (charset.startsWith("iso-8859-"))
    {
        return 28590 + charset.mid(9).toUInt();
    }

    if (charset.startsWith("windows-"))
    {
        return charset.mid(8).toUInt();
    }

    if (charset.startsWith("cp"))
    {
        return charset.mid(2).toUInt();
    }

    return 0;
}

/*
 * Removes comments in parentheses from a structured header value.
 *
 * Parameters:
 * - value: Header value.
 *
 * Returns: Value without comments.
 */
static QByteArray withoutComments(const QByteArray &value)
{
    QByteArray result;
    int depth = 0;
    bool quoted = false;

    for (qsizetype i = 0; i < value.size(); ++i)
    {
        const char character = value.at(i);

        if (character == '\\' && i + 1 < value.size())
        {
            if (depth == 0)
            {
                result.append(character).append(value.at(i + 1));
            }

            ++i;
        }
        else if (character == '"' && depth == 0)
        {
            quoted = !quoted;
            result.append(character);
        }
        else if (character == '(' && !quoted)
        {
            ++depth;
        }
        else if (character == ')' && !quoted && depth > 0)
        {
            --depth;
        }
        else if (depth == 0)
        {
            result.append(character);
        }
    }

    return result;
}

/*
 * Splits a value like "text/plain; charset=utf-8; name*0=..." (RFC 2045, RFC 2231).
 *
 * Parameters:
 * - header: Header value.
 *
 * Returns: Value and parameters.
 */
static ParameterValue parseParameters(const QByteArray &header)
{
    ParameterValue result;
    const QByteArray text = withoutComments(header);
    QList<QByteArray> pieces;
    QByteArray current;
    bool quoted = false;

    for (qsizetype i = 0; i < text.size(); ++i)
    {
        const char character = text.at(i);

        if (character == '\\' && quoted && i + 1 < text.size())
        {
            // Many senders put unescaped Windows paths here; safeFileName removes them later
            current.append(text.at(++i));
        }
        else if (character == '"')
        {
            quoted = !quoted;
        }
        else if (character == ';' && !quoted)
        {
            pieces.append(current);
            current.clear();
        }
        else
        {
            current.append(character);
        }
    }

    pieces.append(current);
    result.value = pieces.takeFirst().trimmed().toLower();

    // Pieces of split parameters: name -> number -> (value, percent encoded)
    QHash<QByteArray, QMap<int, QPair<QByteArray, bool>>> split;

    for (const QByteArray &piece : std::as_const(pieces))
    {
        const qsizetype equal = piece.indexOf('=');

        if (equal <= 0)
        {
            continue;
        }

        QByteArray name = piece.left(equal).trimmed().toLower();
        const QByteArray value = piece.mid(equal + 1).trimmed();

        if (!name.contains('*'))
        {
            result.parameters.insert(name, Mime::decodeHeader(value));

            continue;
        }

        const bool encoded = name.endsWith('*');

        if (encoded)
        {
            name.chop(1);
        }

        const qsizetype star = name.indexOf('*');
        const int number = star < 0 ? 0 : name.mid(star + 1).toInt();
        split[star < 0 ? name : name.left(star)].insert(number, { value, encoded });
    }

    for (auto it = split.constBegin(); it != split.constEnd(); ++it)
    {
        QByteArray charset = "utf-8";
        QByteArray bytes;
        bool first = true;

        for (const auto &part : it.value())
        {
            QByteArray value = part.first;

            if (part.second)
            {
                // The first piece starts with charset'language'
                const qsizetype quote = first ? value.indexOf('\'') : -1;
                const qsizetype second = quote < 0 ? -1 : value.indexOf('\'', quote + 1);

                if (second >= 0)
                {
                    charset = value.left(quote);
                    value = value.mid(second + 1);
                }

                value = QByteArray::fromPercentEncoding(value);
            }

            bytes += value;
            first = false;
        }

        result.parameters.insert(it.key(), cleanLine(Mime::decodeCharset(bytes, charset)));
    }

    return result;
}

/*
 * Decodes the transfer encoding of a body.
 *
 * Parameters:
 * - body: Encoded body.
 * - encoding: Lower case name of the encoding.
 *
 * Returns: Decoded body.
 */
static QByteArray decodeBody(const QByteArray &body, const QByteArray &encoding)
{
    if (encoding == "base64")
    {
        return QByteArray::fromBase64(body);
    }

    if (encoding == "quoted-printable")
    {
        return decodeQuotedPrintable(body, false);
    }

    return body;
}

/*
 * Splits the body of a multipart container.
 *
 * Parameters:
 * - body: Body.
 * - boundary: Boundary without the leading dashes.
 *
 * Returns: Parts.
 */
static QList<QByteArray> splitParts(const QByteArray &body, const QByteArray &boundary)
{
    QList<QByteArray> parts;
    const QByteArray marker = "--" + boundary;
    qsizetype partStart = -1;
    qsizetype position = 0;

    while (position < body.size() && parts.size() < MAX_PARTS)
    {
        qsizetype lineEnd = body.indexOf('\n', position);
        lineEnd = lineEnd < 0 ? body.size() : lineEnd;

        if (body.mid(position, marker.size()) == marker)
        {
            const QByteArray rest = body.mid(position + marker.size(), lineEnd - position - marker.size()).trimmed();

            // Another boundary may start with this one
            if (rest.isEmpty() || rest == "--")
            {
                if (partStart >= 0)
                {
                    // The line break before the boundary belongs to the boundary
                    qsizetype end = position;
                    end -= end > partStart && body.at(end - 1) == '\n' ? 1 : 0;
                    end -= end > partStart && body.at(end - 1) == '\r' ? 1 : 0;
                    parts.append(body.mid(partStart, end - partStart));
                }

                partStart = lineEnd + 1;

                if (rest == "--")
                {
                    return parts;
                }
            }
        }

        position = lineEnd + 1;
    }

    // Cut off mail: keep what arrived
    if (partStart >= 0 && partStart < body.size() && parts.size() < MAX_PARTS)
    {
        parts.append(body.mid(partStart));
    }

    return parts;
}

/*
 * Reads one part of a mail and everything in it.
 *
 * Parameters:
 * - raw: Part with headers.
 * - depth: Nesting depth.
 * - budget: Number of parts that may still be read.
 * - message: Receives text and attachments.
 */
static void parsePart(const QByteArray &raw, int depth, int &budget, MailMessage &message)
{
    if (depth > MAX_DEPTH || --budget < 0)
    {
        return;
    }

    qsizetype bodyStart = 0;
    const qsizetype headerSize = headerLength(raw, &bodyStart);
    const QList<HeaderField> fields = splitHeaders(raw.left(headerSize));
    const ParameterValue type = parseParameters(headerValue(fields, "content-type"));
    const ParameterValue disposition = parseParameters(headerValue(fields, "content-disposition"));
    const QByteArray encoding = withoutComments(headerValue(fields, "content-transfer-encoding")).trimmed().toLower();
    const QByteArray mimeType = type.value.isEmpty() ? QByteArray("text/plain") : type.value;
    const QByteArray body = raw.mid(bodyStart);

    if (mimeType.startsWith("multipart/"))
    {
        const QByteArray boundary = type.parameters.value("boundary").toUtf8();

        if (boundary.isEmpty())
        {
            message.text += Mime::decodeCharset(body, QByteArray());

            return;
        }

        const QList<QByteArray> parts = splitParts(body, boundary);

        for (const QByteArray &part : parts)
        {
            parsePart(part, depth + 1, budget, message);
        }

        return;
    }

    QString name = disposition.parameters.value("filename");
    name = name.isEmpty() ? type.parameters.value("name") : name;
    const bool isText = mimeType == "text/plain" || mimeType == "text/html";

    if (isText && disposition.value != "attachment" && name.isEmpty())
    {
        QString text = Mime::decodeCharset(decodeBody(body, encoding), type.parameters.value("charset").toLatin1());
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        QString &target = mimeType == "text/html" ? message.html : message.text;

        if (!target.isEmpty())
        {
            target += mimeType == "text/html" ? QStringLiteral("<hr>") : QStringLiteral("\n\n");
        }

        target += text;

        return;
    }

    MailAttachment attachment;
    attachment.mimeType = QString::fromLatin1(mimeType);
    attachment.data = decodeBody(body, encoding);
    attachment.contentId = QString::fromUtf8(headerValue(fields, "content-id")).remove(QLatin1Char('<')).remove(QLatin1Char('>')).trimmed();

    if (name.isEmpty())
    {
        name = mimeType == "message/rfc822" ? QStringLiteral("mail.eml") : QStringLiteral("attachment");
    }

    attachment.name = Mime::safeFileName(name);
    message.attachments.append(attachment);
}

/*
 * Reads the date of a mail.
 *
 * Parameters:
 * - value: Header value.
 *
 * Returns: Local time, invalid when the date cannot be read.
 */
static QDateTime parseDate(const QByteArray &value)
{
    QByteArray text = withoutComments(value).simplified();

    // Old names of the UTC zone
    for (const char *zone_ptr : { " GMT", " UTC", " UT", " Z" })
    {
        if (text.endsWith(zone_ptr))
        {
            text = text.left(text.lastIndexOf(' ')) + " +0000";
        }
    }

    const QDateTime date = QDateTime::fromString(QString::fromLatin1(text), Qt::RFC2822Date);

    return date.isValid() ? date.toLocalTime() : QDateTime();
}

/*
 * Encodes a header value; non-ASCII text becomes encoded words of at most 75 characters.
 *
 * Parameters:
 * - text: Text.
 *
 * Returns: ASCII header value.
 */
static QByteArray encodeHeader(const QString &text)
{
    const QString clean = cleanLine(text);
    bool ascii = !clean.contains(QStringLiteral("=?"));

    for (const QChar character : clean)
    {
        ascii = ascii && character.unicode() < 0x7F;
    }

    if (ascii)
    {
        return clean.toLatin1();
    }

    QByteArrayList words;
    QByteArray chunk;
    const QList<uint> characters = clean.toUcs4();

    for (const uint character : characters)
    {
        const char32_t code = character;
        const QByteArray bytes = QString::fromUcs4(&code, 1).toUtf8();

        if (chunk.size() + bytes.size() > 42)
        {
            words.append("=?utf-8?B?" + chunk.toBase64() + "?=");
            chunk.clear();
        }

        chunk += bytes;
    }

    words.append("=?utf-8?B?" + chunk.toBase64() + "?=");

    return words.join("\r\n ");
}

/*
 * Encodes a list of addresses, one per line.
 *
 * Parameters:
 * - addresses: Addresses.
 *
 * Returns: Header value.
 */
static QByteArray encodeAddresses(const QList<MailAddress> &addresses)
{
    QByteArrayList parts;

    for (const MailAddress &address : addresses)
    {
        const QByteArray email = cleanLine(address.email).toUtf8();
        const QString name = cleanLine(address.name);

        if (name.isEmpty())
        {
            parts.append(email);

            continue;
        }

        QByteArray encoded = encodeHeader(name);

        if (!encoded.startsWith("=?"))
        {
            encoded = '"' + encoded.replace('\\', "\\\\").replace('"', "\\\"") + '"';
        }

        parts.append(encoded + " <" + email + '>');
    }

    return parts.join(",\r\n ");
}

/*
 * Encodes data in base64 with lines of 76 characters.
 *
 * Parameters:
 * - data: Data.
 *
 * Returns: Encoded lines, each with a line end.
 */
static QByteArray base64Lines(const QByteArray &data)
{
    const QByteArray encoded = data.toBase64();
    QByteArray result;
    result.reserve(encoded.size() + encoded.size() / 38 + 2);

    for (qsizetype i = 0; i < encoded.size(); i += 76)
    {
        result += encoded.mid(i, 76) + "\r\n";
    }

    return result;
}

/*
 * Encodes text as a text/plain part.
 *
 * Parameters:
 * - text: Text.
 *
 * Returns: Part headers, empty line and body.
 */
static QByteArray textPart(const QString &text)
{
    QString normal = text;
    normal.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    // Rich text editors use these for line and paragraph ends
    normal.replace(QChar(0x2028), QLatin1Char('\n')).replace(QChar(0x2029), QLatin1Char('\n'));
    const QByteArrayList lines = normal.toUtf8().split('\n');
    bool plain = true;

    for (const QByteArray &line : lines)
    {
        plain = plain && line.size() <= MAX_PLAIN_LINE;

        for (const char character : line)
        {
            plain = plain && static_cast<quint8>(character) < 0x7F && (static_cast<quint8>(character) >= 0x20 || character == '\t');
        }
    }

    const QByteArray body = lines.join("\r\n") + "\r\n";

    if (plain)
    {
        return "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: 7bit\r\n\r\n" + body;
    }

    return "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n" + base64Lines(body);
}

QString MailAddress::toString() const
{
    if (name.isEmpty())
    {
        return email;
    }

    static const QRegularExpression simple(QStringLiteral("^[\\p{L}\\p{N} _'-]+$"));

    if (simple.match(name).hasMatch())
    {
        return QStringLiteral("%1 <%2>").arg(name, email);
    }

    QString quoted = name;
    quoted.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));

    return QLatin1Char('"') + quoted + QStringLiteral("\" <") + email + QLatin1Char('>');
}

namespace Mime
{
QString decodeCharset(const QByteArray &data, const QByteArray &charset)
{
    const QByteArray name = charset.trimmed().toLower();

    if (data.isEmpty())
    {
        return QString();
    }

    if (name.isEmpty() || name == "utf-8" || name == "utf8" || name == "us-ascii" || name == "ascii")
    {
        QStringDecoder decoder(QStringDecoder::Utf8);
        const QString text = decoder.decode(data);

        // Mislabelled western text is common
        return decoder.hasError() ? decodeCharset(data, "windows-1252") : text;
    }

    const UINT page = codePage(name);

    if (page != 0 && data.size() < INT_MAX)
    {
        const int size = MultiByteToWideChar(page, 0, data.constData(), static_cast<int>(data.size()), nullptr, 0);

        if (size > 0)
        {
            QString text(size, Qt::Uninitialized);
            MultiByteToWideChar(page, 0, data.constData(), static_cast<int>(data.size()),
                                reinterpret_cast<wchar_t *>(text.data()), size);

            return text;
        }
    }

    QStringDecoder decoder(name.constData());

    if (decoder.isValid())
    {
        return decoder.decode(data);
    }

    return QString::fromLatin1(data);
}

QString decodeHeader(const QByteArray &value)
{
    static const QRegularExpression word(QStringLiteral("=\\?([^?\\s]+)\\?([BbQq])\\?([^?]*)\\?="));
    // Latin-1 keeps every byte, so raw 8-bit text can be decoded afterwards
    const QString source = QString::fromLatin1(value);
    QString result;
    QByteArray pending;
    QByteArray pendingCharset;
    qsizetype position = 0;
    QRegularExpressionMatchIterator it = word.globalMatch(source);

    while (it.hasNext())
    {
        const QRegularExpressionMatch match = it.next();
        const QString between = source.mid(position, match.capturedStart() - position);
        // RFC 2231 allows a language after the character set
        const QByteArray charset = match.captured(1).section(QLatin1Char('*'), 0, 0).toLatin1().toLower();
        const bool joined = position > 0 && between.trimmed().isEmpty();

        // Neighbouring words of one character set are decoded together: characters may be split
        if (!joined || charset != pendingCharset)
        {
            result += decodeCharset(pending, pendingCharset);
            pending.clear();
        }

        if (!joined)
        {
            result += decodeCharset(between.toLatin1(), QByteArray());
        }

        pendingCharset = charset;
        const QByteArray data = match.captured(3).toLatin1();
        pending += match.captured(2).toUpper() == QLatin1String("B") ? QByteArray::fromBase64(data) : decodeQuotedPrintable(data, true);
        position = match.capturedEnd();
    }

    result += decodeCharset(pending, pendingCharset);
    result += decodeCharset(source.mid(position).toLatin1(), QByteArray());

    return cleanLine(result);
}

QList<MailAddress> parseAddresses(const QString &list)
{
    QList<MailAddress> result;
    QString phrase;
    QString angle;
    bool quoted = false;
    bool inAngle = false;
    bool hasAngle = false;
    int comment = 0;

    // Stores the address read so far
    auto finish = [&]()
    {
        MailAddress address;
        address.email = cleanLine(hasAngle ? angle : phrase);
        address.name = hasAngle ? decodeHeader(phrase.simplified().toUtf8()) : QString();
        address.email.remove(QLatin1Char(' '));

        if (address.name == address.email)
        {
            address.name.clear();
        }

        if (!address.email.isEmpty())
        {
            result.append(address);
        }

        phrase.clear();
        angle.clear();
        hasAngle = false;
        inAngle = false;
    };

    for (qsizetype i = 0; i < list.size(); ++i)
    {
        const QChar character = list.at(i);

        if (character == QLatin1Char('\\') && (quoted || comment > 0) && i + 1 < list.size())
        {
            ++i;

            if (quoted)
            {
                phrase.append(list.at(i));
            }
        }
        else if (comment > 0)
        {
            comment += character == QLatin1Char('(') ? 1 : 0;
            comment -= character == QLatin1Char(')') ? 1 : 0;
        }
        else if (character == QLatin1Char('"') && !inAngle)
        {
            quoted = !quoted;
        }
        else if (quoted)
        {
            phrase.append(character);
        }
        else if (character == QLatin1Char('('))
        {
            ++comment;
        }
        else if (character == QLatin1Char('<'))
        {
            inAngle = true;
            hasAngle = true;
            angle.clear();
        }
        else if (character == QLatin1Char('>'))
        {
            inAngle = false;
        }
        else if (inAngle)
        {
            angle.append(character);
        }
        else if (character == QLatin1Char(':'))
        {
            // Group name, e.g. "undisclosed-recipients:;"
            phrase.clear();
        }
        else if (character == QLatin1Char(',') || character == QLatin1Char(';'))
        {
            finish();
        }
        else
        {
            phrase.append(character);
        }
    }

    finish();

    return result;
}

bool isValidAddress(const QString &email)
{
    static const QRegularExpression valid(QStringLiteral("\\A[^\\s<>()\\[\\]\\\\,;:\"@\\x00-\\x1F\\x7F]+@[^\\s<>()\\\\,;:\"@\\x00-\\x1F\\x7F]+\\z"));

    return email.size() <= 254 && valid.match(email).hasMatch();
}

QString joinAddresses(const QList<MailAddress> &addresses)
{
    QStringList parts;

    for (const MailAddress &address : addresses)
    {
        parts.append(address.toString());
    }

    return parts.join(QStringLiteral(", "));
}

MailMessage parseHeaders(const QByteArray &raw)
{
    MailMessage message;
    qsizetype bodyStart = 0;
    const qsizetype size = headerLength(raw, &bodyStart);
    const QList<HeaderField> fields = splitHeaders(raw.left(size));

    // Header bytes may be raw UTF-8 (RFC 6532); addresses are split before words are decoded
    auto addresses = [&fields](const char *name_ptr)
    {
        return parseAddresses(decodeCharset(headerValue(fields, name_ptr), QByteArray()));
    };

    message.from = addresses("from");
    message.replyTo = addresses("reply-to");
    message.to = addresses("to");
    message.cc = addresses("cc");
    message.subject = decodeHeader(headerValue(fields, "subject"));
    message.messageId = cleanLine(QString::fromUtf8(headerValue(fields, "message-id")));
    message.references = cleanLine(QString::fromUtf8(headerValue(fields, "references")));
    message.date = parseDate(headerValue(fields, "date"));
    message.mixed = headerValue(fields, "content-type").toLower().startsWith("multipart/mixed");

    return message;
}

MailMessage parse(const QByteArray &raw)
{
    MailMessage message = parseHeaders(raw);
    int budget = MAX_PARTS;
    parsePart(raw, 0, budget, message);

    // Pictures the HTML text refers to are part of the text, not attachments
    for (MailAttachment &attachment : message.attachments)
    {
        attachment.embedded = !attachment.contentId.isEmpty()
            && message.html.contains(QStringLiteral("cid:") + attachment.contentId, Qt::CaseInsensitive);
    }

    return message;
}

QByteArray build(const OutgoingMail &mail)
{
    const QByteArray domain = cleanLine(mail.from.email).section(QLatin1Char('@'), -1).toUtf8();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QLocale english = QLocale::c();
    QByteArray raw;
    raw += "Date: " + english.toString(now, QStringLiteral("ddd, dd MMM yyyy HH:mm:ss")).toLatin1() + " +0000\r\n";
    raw += "From: " + encodeAddresses({ mail.from }) + "\r\n";

    if (!mail.to.isEmpty())
    {
        raw += "To: " + encodeAddresses(mail.to) + "\r\n";
    }

    if (!mail.cc.isEmpty())
    {
        raw += "Cc: " + encodeAddresses(mail.cc) + "\r\n";
    }

    raw += "Subject: " + encodeHeader(mail.subject) + "\r\n";
    raw += "Message-ID: <" + SecureMemory::randomToken(16).toLatin1() + '@' + domain + ">\r\n";

    if (!mail.inReplyTo.isEmpty())
    {
        // Folded between the identifiers, so no line gets too long
        const QByteArray references = cleanLine(mail.references).simplified().toUtf8();
        raw += "In-Reply-To: " + cleanLine(mail.inReplyTo).toUtf8() + "\r\n";
        raw += "References: " + QByteArray(references).replace(' ', "\r\n ") + "\r\n";
    }

    raw += "MIME-Version: 1.0\r\n";

    if (mail.attachments.isEmpty())
    {
        return raw + textPart(mail.text);
    }

    const QByteArray boundary = "=_" + SecureMemory::randomToken(16).toLatin1();
    raw += "Content-Type: multipart/mixed; boundary=\"" + boundary + "\"\r\n\r\n";
    raw += "--" + boundary + "\r\n" + textPart(mail.text);

    for (const MailAttachment &attachment : mail.attachments)
    {
        const QByteArray type = attachment.mimeType.isEmpty() ? QByteArray("application/octet-stream") : cleanLine(attachment.mimeType).toLatin1();
        raw += "--" + boundary + "\r\n";
        raw += "Content-Type: " + type + "\r\n";
        raw += "Content-Transfer-Encoding: base64\r\n";
        raw += "Content-Disposition: attachment;\r\n filename*=utf-8''" + cleanLine(attachment.name).toUtf8().toPercentEncoding() + "\r\n\r\n";
        raw += base64Lines(attachment.data);
    }

    raw += "--" + boundary + "--\r\n";

    return raw;
}

QString safeFileName(const QString &name)
{
    static const QRegularExpression reserved(QStringLiteral("[<>:\"/\\\\|?*]"));
    static const QRegularExpression device(QStringLiteral("^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\\.|$)"),
                                           QRegularExpression::CaseInsensitiveOption);
    QString result = cleanLine(name);
    result = result.section(QLatin1Char('/'), -1).section(QLatin1Char('\\'), -1);
    result.replace(reserved, QStringLiteral("_"));

    // Windows drops dots and spaces at the end, which can disguise the type
    while (result.endsWith(QLatin1Char('.')) || result.endsWith(QLatin1Char(' ')))
    {
        result.chop(1);
    }

    if (result.size() > 150)
    {
        const QString suffix = result.section(QLatin1Char('.'), -1).left(20);
        result = result.left(120) + QLatin1Char('.') + suffix;
    }

    if (result.isEmpty())
    {
        return QStringLiteral("attachment");
    }

    return device.match(result).hasMatch() ? QLatin1Char('_') + result : result;
}

bool isViewable(const QString &name)
{
    // No type that can run by itself, and no Office files with macros
    static const QStringList TYPES
    {
        QStringLiteral("pdf"), QStringLiteral("docx"), QStringLiteral("pptx"), QStringLiteral("xlsx"), QStringLiteral("jpg"),
        QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"), QStringLiteral("mp4"), QStringLiteral("avi"), QStringLiteral("mkv")
    };
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));

    return dot > 0 && TYPES.contains(name.mid(dot + 1).toLower());
}
}
