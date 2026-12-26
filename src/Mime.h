#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

// One mail address with its display name
struct MailAddress
{
    // Display name (may be empty)
    QString name;
    // Address: local@domain
    QString email;

    /*
     * Returns: Text for a header field or an address box, quoted where needed.
     */
    QString toString() const;
};

// Attachment or embedded picture of a mail
struct MailAttachment
{
    // File name, without any path
    QString name;
    // Media type, lower case
    QString mimeType;
    // Content-ID without angle brackets (embedded pictures)
    QString contentId;
    // Decoded content
    QByteArray data;
    // True when the text refers to it (not shown in the list of attachments)
    bool embedded = false;
};

// Decoded mail
struct MailMessage
{
    // Senders
    QList<MailAddress> from;
    // Addresses replies should go to (may be empty)
    QList<MailAddress> replyTo;
    // Recipients
    QList<MailAddress> to;
    // Recipients of copies
    QList<MailAddress> cc;
    // Subject
    QString subject;
    // Message-ID with angle brackets
    QString messageId;
    // References and Message-ID of earlier mails of the conversation
    QString references;
    // Time the mail was sent
    QDateTime date;
    // Plain text body
    QString text;
    // HTML body (empty when the mail has plain text only)
    QString html;
    // Attachments and embedded pictures
    QList<MailAttachment> attachments;
    // True when the mail probably has attachments (known from the headers alone)
    bool mixed = false;
};

// Mail that is about to be sent
struct OutgoingMail
{
    // Sender
    MailAddress from;
    // Recipients
    QList<MailAddress> to;
    // Recipients of copies
    QList<MailAddress> cc;
    // Subject
    QString subject;
    // Plain text body
    QString text;
    // Message-ID this mail answers (may be empty)
    QString inReplyTo;
    // References header (may be empty)
    QString references;
    // Attachments
    QList<MailAttachment> attachments;
};

// Reads and writes mails (RFC 5322, MIME). The input comes from strangers: every function
// accepts any bytes, nesting is limited and header values never contain line breaks.
namespace Mime
{
    /*
     * Decodes a complete mail.
     *
     * Parameters:
     * - raw: Mail as sent by the server.
     *
     * Returns: Decoded mail.
     */
    MailMessage parse(const QByteArray &raw);

    /*
     * Decodes the headers of a mail only.
     *
     * Parameters:
     * - raw: Header block.
     *
     * Returns: Mail without body.
     */
    MailMessage parseHeaders(const QByteArray &raw);

    /*
     * Decodes encoded words (RFC 2047) of a header value.
     *
     * Parameters:
     * - value: Header value.
     *
     * Returns: Text without control characters.
     */
    QString decodeHeader(const QByteArray &value);

    /*
     * Converts bytes to text.
     *
     * Parameters:
     * - data: Bytes.
     * - charset: Name of the character set (may be empty or unknown).
     *
     * Returns: Text.
     */
    QString decodeCharset(const QByteArray &data, const QByteArray &charset);

    /*
     * Splits a list of addresses. Encoded words are decoded after splitting, so a display
     * name cannot smuggle in another address.
     *
     * Parameters:
     * - list: Comma or semicolon separated addresses.
     *
     * Returns: Addresses.
     */
    QList<MailAddress> parseAddresses(const QString &list);

    /*
     * Checks an address before it is used in SMTP commands.
     *
     * Parameters:
     * - email: Address.
     *
     * Returns: True when it is a plain local@domain address.
     */
    bool isValidAddress(const QString &email);

    /*
     * Joins addresses for a header or an address box.
     *
     * Parameters:
     * - addresses: Addresses.
     *
     * Returns: Comma separated text.
     */
    QString joinAddresses(const QList<MailAddress> &addresses);

    /*
     * Builds a mail. It gives away nothing about the computer: the time is UTC, there is no
     * program name and the Message-ID is random.
     *
     * Parameters:
     * - mail: Content.
     *
     * Returns: Mail with CRLF line ends.
     */
    QByteArray build(const OutgoingMail &mail);

    /*
     * Makes a file name safe: no path, no reserved characters or names.
     *
     * Parameters:
     * - name: Name given by the sender.
     *
     * Returns: File name, never empty.
     */
    QString safeFileName(const QString &name);

    /*
     * Tells whether another program may be asked to show a file: documents, pictures and videos only.
     *
     * Parameters:
     * - name: Safe file name.
     *
     * Returns: True for the types on the list.
     */
    bool isViewable(const QString &name);
}
