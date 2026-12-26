#include "SmtpClient.h"

#include "SecureMemory.h"

// Time until the server has to answer, in milliseconds (large mails take a while)
static const int REPLY_TIMEOUT_MS = 300000;
// Longest answer that is accepted, in bytes
static const qsizetype MAX_REPLY = 256 * 1024;

SmtpClient::SmtpClient(Settings *settings_ptr, DohResolver *resolver_ptr, QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_connection(settings_ptr, resolver_ptr)
    , m_greeted(false)
    , m_finished(false)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(REPLY_TIMEOUT_MS);
    connect(&m_timeout, &QTimer::timeout, this, [this]()
    {
        finish(tr("%1 does not answer.").arg(m_account.smtpHost));
    });
    connect(&m_connection, &MailConnection::received, this, &SmtpClient::readReplies);
    connect(&m_connection, &MailConnection::failed, this, &SmtpClient::finish);
    connect(&m_connection, &MailConnection::ready, this, [this]()
    {
        m_timeout.start();

        // After STARTTLS there is no second greeting
        if (m_greeted)
        {
            greet();

            return;
        }

        m_handler = [this](int code, const QByteArray &text)
        {
            if (code != 220)
            {
                finish(tr("%1 refuses the connection: %2").arg(m_account.smtpHost, QString::fromUtf8(text)));

                return;
            }

            m_greeted = true;
            greet();
        };
    });
}

void SmtpClient::send(const MailAccount &account, const QStringList &recipients, const QByteArray &raw)
{
    m_account = account;
    m_recipients = recipients;
    m_raw = raw;
    m_connection.open(account.smtpHost, account.smtpPort, account.smtpSecurity == MailAccount::StartTls);
}

void SmtpClient::readReplies()
{
    m_buffer += m_connection.receive();

    if (m_buffer.size() + m_reply.size() > MAX_REPLY)
    {
        finish(tr("The answer of %1 cannot be read.").arg(m_account.smtpHost));

        return;
    }

    while (!m_finished)
    {
        const qsizetype lineEnd = m_buffer.indexOf('\n');

        if (lineEnd < 0)
        {
            return;
        }

        const QByteArray line = m_buffer.left(lineEnd).trimmed();
        m_buffer.remove(0, lineEnd + 1);
        m_reply += line.mid(4) + '\n';

        // "250-" announces more lines
        if (line.size() > 3 && line.at(3) == '-')
        {
            continue;
        }

        const QByteArray text = m_reply.trimmed();
        m_reply.clear();
        const ReplyHandler handler = m_handler;
        m_handler = nullptr;

        if (handler)
        {
            handler(line.left(3).toInt(), text);
        }
    }
}

void SmtpClient::command(const QByteArray &line, const ReplyHandler &handler)
{
    m_handler = handler;
    m_connection.send(line + "\r\n");
    m_timeout.start();
}

void SmtpClient::greet()
{
    // Neither the name nor the address of this computer is given away
    command("EHLO [127.0.0.1]", [this](int code, const QByteArray &text)
    {
        if (code != 250)
        {
            finish(QString::fromUtf8(text));

            return;
        }

        if (m_connection.isEncrypted())
        {
            signIn(text);

            return;
        }

        command("STARTTLS", [this](int startCode, const QByteArray &)
        {
            if (startCode != 220 || !m_buffer.isEmpty())
            {
                finish(tr("%1 does not offer an encrypted connection.").arg(m_account.smtpHost));

                return;
            }

            m_connection.startTls();
        });
    });
}

void SmtpClient::signIn(const QByteArray &offers)
{
    const QByteArray user = m_account.userName.toUtf8();
    const QByteArray password = m_account.password.toUtf8();
    SecureMemory::wipe(m_account.password);
    QByteArrayList methods;

    for (const QByteArray &line : offers.toUpper().split('\n'))
    {
        if (line.startsWith("AUTH "))
        {
            methods = line.mid(5).simplified().split(' ');
        }
    }

    const ReplyHandler result = [this](int code, const QByteArray &text)
    {
        if (code != 235)
        {
            finish(tr("Signing in failed: %1").arg(QString::fromUtf8(text)));

            return;
        }

        sendEnvelope();
    };

    if (AccountStore::usesWebSignIn(m_account.imapHost))
    {
        if (!methods.contains("XOAUTH2"))
        {
            finish(tr("%1 does not allow signing in with the browser.").arg(m_account.smtpHost));

            return;
        }

        // The access token takes the place of the password
        command("AUTH XOAUTH2 " + ("user=" + user + "\x01" "auth=Bearer " + password + "\x01\x01").toBase64(), [this, result](int code, const QByteArray &text)
        {
            // A refusal comes as a question first; an empty answer brings the real reply
            if (code == 334)
            {
                command(QByteArray(), result);

                return;
            }

            result(code, text);
        });
    }
    else if (methods.contains("PLAIN"))
    {
        command("AUTH PLAIN " + (QByteArray(1, '\0') + user + QByteArray(1, '\0') + password).toBase64(), result);
    }
    else if (methods.contains("LOGIN"))
    {
        command("AUTH LOGIN", [this, user, password, result](int code, const QByteArray &text)
        {
            if (code != 334)
            {
                result(code, text);

                return;
            }

            command(user.toBase64(), [this, password, result](int userCode, const QByteArray &userText)
            {
                if (userCode != 334)
                {
                    result(userCode, userText);

                    return;
                }

                command(password.toBase64(), result);
            });
        });
    }
    else
    {
        finish(tr("%1 does not allow signing in with a password.").arg(m_account.smtpHost));
    }
}

void SmtpClient::sendEnvelope()
{
    command("MAIL FROM:<" + m_account.email.toUtf8() + '>', [this](int code, const QByteArray &text)
    {
        if (code != 250)
        {
            finish(tr("The sender was refused: %1").arg(QString::fromUtf8(text)));

            return;
        }

        sendRecipient();
    });
}

void SmtpClient::sendRecipient()
{
    if (!m_recipients.isEmpty())
    {
        const QString recipient = m_recipients.takeFirst();
        command("RCPT TO:<" + recipient.toUtf8() + '>', [this, recipient](int code, const QByteArray &text)
        {
            // All or nothing: a mail that reaches only some recipients is hard to repair
            if (code != 250 && code != 251)
            {
                finish(tr("%1 was refused: %2").arg(recipient, QString::fromUtf8(text)));

                return;
            }

            sendRecipient();
        });

        return;
    }

    command("DATA", [this](int code, const QByteArray &text)
    {
        if (code != 354)
        {
            finish(QString::fromUtf8(text));

            return;
        }

        // A dot at the start of a line is doubled, a single dot ends the mail
        QByteArray data = m_raw;
        data.replace("\r\n.", "\r\n..");
        m_connection.send(data);
        SecureMemory::wipe(data);
        command(m_raw.endsWith("\r\n") ? "." : "\r\n.", [this](int endCode, const QByteArray &endText)
        {
            if (endCode != 250)
            {
                finish(tr("The mail was refused: %1").arg(QString::fromUtf8(endText)));

                return;
            }

            m_connection.send("QUIT\r\n");
            finish(QString());
        });
    });
}

void SmtpClient::finish(const QString &error)
{
    if (m_finished)
    {
        return;
    }

    m_finished = true;
    m_timeout.stop();
    m_connection.close();
    SecureMemory::wipe(m_raw);
    SecureMemory::wipe(m_account.password);
    emit finished(error.isEmpty(), error);
    deleteLater();
}
