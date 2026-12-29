#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// One element of an IMAP response: an atom, a string or a list
struct ImapToken
{
    // Kind of the element
    enum Type
    {
        Atom,     // Word, number, flag or [response code]
        String,   // Quoted string or literal
        List      // Elements in parentheses
    };

    // Kind
    Type type = Atom;
    // Text of an atom or string
    QByteArray text;
    // Elements of a list
    QList<ImapToken> items;

    /*
     * Compares an atom without regard to case.
     *
     * Parameters:
     * - word_ptr: Expected word.
     *
     * Returns: True when this is that atom.
     */
    bool is(const char *word_ptr) const;
};

// Reads IMAP responses (RFC 9051). The server is not trusted: every input is accepted,
// nesting is limited.
namespace ImapParser
{
    /*
     * Splits a complete response into its elements.
     *
     * Parameters:
     * - response: Response without the final line end, literals included.
     *
     * Returns: Elements.
     */
    QList<ImapToken> parse(const QByteArray &response);

    /*
     * Finds the size of a literal announced at the end of a line.
     *
     * Parameters:
     * - line: Line without line end.
     *
     * Returns: Number of bytes that follow, -1 when there is no literal.
     */
    qint64 literalSize(const QByteArray &line);

    /*
     * Decodes a mailbox name (modified UTF-7).
     *
     * Parameters:
     * - name: Name as sent by the server.
     *
     * Returns: Readable name.
     */
    QString decodeMailbox(const QByteArray &name);

    /*
     * Encodes a mailbox name (modified UTF-7).
     *
     * Parameters:
     * - name: Readable name.
     *
     * Returns: Name for the server.
     */
    QByteArray encodeMailbox(const QString &name);
}
