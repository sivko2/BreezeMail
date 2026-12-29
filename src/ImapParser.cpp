#include "ImapParser.h"

// Deepest nesting of lists that is followed
static const int MAX_DEPTH = 32;

/*
 * Reads the elements of a list.
 *
 * Parameters:
 * - data: Response.
 * - position: Position, moved past the elements and the closing parenthesis.
 * - depth: Nesting depth.
 *
 * Returns: Elements.
 */
static QList<ImapToken> parseItems(const QByteArray &data, qsizetype &position, int depth)
{
    QList<ImapToken> items;

    while (position < data.size())
    {
        const char character = data.at(position);
        ImapToken token;

        if (character == ' ' || character == '\r' || character == '\n')
        {
            ++position;

            continue;
        }

        if (character == ')')
        {
            ++position;

            // On the top level it is part of a human readable text
            if (depth > 0)
            {
                return items;
            }

            continue;
        }

        if (character == '(')
        {
            ++position;

            if (depth >= MAX_DEPTH)
            {
                position = data.size();

                return items;
            }

            token.type = ImapToken::List;
            token.items = parseItems(data, position, depth + 1);
            items.append(token);

            continue;
        }

        if (character == '"')
        {
            token.type = ImapToken::String;
            ++position;

            while (position < data.size() && data.at(position) != '"')
            {
                if (data.at(position) == '\\' && position + 1 < data.size())
                {
                    ++position;
                }

                token.text.append(data.at(position));
                ++position;
            }

            ++position;
            items.append(token);

            continue;
        }

        if (character == '{')
        {
            const qsizetype lineEnd = data.indexOf("\r\n", position);
            const qint64 size = lineEnd < 0 ? -1 : ImapParser::literalSize(data.mid(position, lineEnd - position));

            if (size >= 0 && size <= data.size() - lineEnd - 2)
            {
                token.type = ImapToken::String;
                token.text = data.mid(lineEnd + 2, size);
                position = lineEnd + 2 + size;
                items.append(token);

                continue;
            }
        }

        // Atom; square brackets keep everything inside together, e.g. BODY[HEADER.FIELDS (FROM)]
        const qsizetype start = position;
        int brackets = 0;

        while (position < data.size())
        {
            const char current = data.at(position);

            if (brackets == 0 && (current == ' ' || current == '(' || current == ')' || current == '\r'))
            {
                break;
            }

            brackets += current == '[' ? 1 : 0;
            brackets -= current == ']' && brackets > 0 ? 1 : 0;
            ++position;
        }

        token.text = data.mid(start, position - start);
        items.append(token);
    }

    return items;
}

bool ImapToken::is(const char *word_ptr) const
{
    return type == Atom && text.compare(word_ptr, Qt::CaseInsensitive) == 0;
}

namespace ImapParser
{
QList<ImapToken> parse(const QByteArray &response)
{
    qsizetype position = 0;

    return parseItems(response, position, 0);
}

qint64 literalSize(const QByteArray &line)
{
    const qsizetype open = line.lastIndexOf('{');

    if (open < 0 || !line.endsWith('}'))
    {
        return -1;
    }

    QByteArray digits = line.mid(open + 1, line.size() - open - 2);

    if (digits.endsWith('+'))
    {
        digits.chop(1);
    }

    bool ok = false;
    const qint64 size = digits.toLongLong(&ok);

    return ok && size >= 0 ? size : -1;
}

QString decodeMailbox(const QByteArray &name)
{
    QString result;
    qsizetype position = 0;

    while (position < name.size())
    {
        const qsizetype shift = name.indexOf('&', position);

        if (shift < 0)
        {
            break;
        }

        const qsizetype end = name.indexOf('-', shift);

        if (end < 0)
        {
            break;
        }

        result += QString::fromUtf8(name.mid(position, shift - position));
        QByteArray encoded = name.mid(shift + 1, end - shift - 1);

        if (encoded.isEmpty())
        {
            result += QLatin1Char('&');
        }
        else
        {
            const QByteArray bytes = QByteArray::fromBase64(encoded.replace(',', '/'));

            for (qsizetype i = 0; i + 1 < bytes.size(); i += 2)
            {
                result += QChar((static_cast<quint8>(bytes.at(i)) << 8) | static_cast<quint8>(bytes.at(i + 1)));
            }
        }

        position = end + 1;
    }

    return result + QString::fromUtf8(name.mid(position));
}

QByteArray encodeMailbox(const QString &name)
{
    QByteArray result;
    // UTF-16 code units that wait for their Base64 form, high byte first
    QByteArray waiting;

    const auto flush = [&result, &waiting]()
    {
        if (!waiting.isEmpty())
        {
            result += '&' + waiting.toBase64(QByteArray::OmitTrailingEquals).replace('/', ',') + '-';
            waiting.clear();
        }
    };

    for (const QChar character : name)
    {
        const char16_t unit = character.unicode();

        if (unit < 0x20 || unit > 0x7E)
        {
            waiting += static_cast<char>(unit >> 8);
            waiting += static_cast<char>(unit & 0xFF);

            continue;
        }

        flush();
        result += static_cast<char>(unit);

        if (unit == '&')
        {
            result += '-';
        }
    }

    flush();

    return result;
}
}
