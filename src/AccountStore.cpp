#include "AccountStore.h"

#include "MicrosoftSignIn.h"
#include "SecureMemory.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

// Name of the encrypted registry value
static const char *const ACCOUNTS_KEY = "Accounts";

// How a provider lets mail programs sign in
enum SignIn
{
    NormalPassword,   // With the password of the account
    AppPassword,      // Only with a password created for mail programs
    WebSignIn         // With the browser (OAuth, see MicrosoftSignIn)
};

// Known mail provider
struct Provider
{
    // Identifier; empty when the provider is not offered in the list of the account dialog
    const char *id_ptr;
    // Name shown to the user
    const char *name_ptr;
    // Domains, separated by spaces; "name." stands for that name in every country
    const char *domains_ptr;
    // Server for reading (port 993, TLS)
    const char *imap_ptr;
    // Server for sending
    const char *smtp_ptr;
    // Port for sending: 465 with TLS or 587 with STARTTLS
    int smtpPort;
    // How to sign in
    SignIn signIn;
    // What the user has to do (may be null)
    const char *note_ptr;
    // Page where the user does it (may be null)
    const char *page_ptr;
};

// Note for providers without own instructions that refuse the normal password
static const char *const APP_PASSWORD_NOTE = QT_TRANSLATE_NOOP("AccountStore", "This provider needs an app password: create one in the security settings of your account.");

// Known mail providers; those with an identifier are offered in this order
static const Provider PROVIDERS[] =
{
    { "gmail", "Gmail", "gmail.com googlemail.com", "imap.gmail.com", "smtp.gmail.com", 465, AppPassword,
      QT_TRANSLATE_NOOP("AccountStore", "Gmail refuses your normal password. Turn on 2-Step Verification in your Google account, create an app password and paste it below."),
      "https://myaccount.google.com/apppasswords" },
    { "icloud", "iCloud Mail", "icloud.com me.com mac.com", "imap.mail.me.com", "smtp.mail.me.com", 587, AppPassword,
      QT_TRANSLATE_NOOP("AccountStore", "iCloud refuses your normal password. Sign in to your Apple Account, open \"Sign-In and Security\", create an app-specific password and paste it "
      "below. With your own domain, enter your @icloud.com address as user name."),
      "https://account.apple.com" },
    { "outlook", "Outlook.com / Hotmail", "outlook. hotmail. live. msn.com", "outlook.office365.com", "smtp-mail.outlook.com", 587, WebSignIn,
      QT_TRANSLATE_NOOP("AccountStore", "You sign in with your browser, so BreezeMail never sees your password. First allow mail programs: open Outlook.com > Settings > Mail > "
      "Forwarding and IMAP, and turn on IMAP."),
      "https://outlook.live.com/mail/0/options" },
    { "qq", "QQ Mail", "qq.com vip.qq.com foxmail.com", "imap.qq.com", "smtp.qq.com", 465, AppPassword,
      QT_TRANSLATE_NOOP("AccountStore", "QQ Mail refuses your QQ password. In QQ Mail on the web, open Settings > Account, turn on IMAP/SMTP and paste the authorization code you get below."),
      "https://mail.qq.com" },
    { "yahoo", "Yahoo Mail", "yahoo. ymail.com rocketmail.com", "imap.mail.yahoo.com", "smtp.mail.yahoo.com", 465, AppPassword,
      QT_TRANSLATE_NOOP("AccountStore", "Yahoo refuses your normal password. Open the security page of your Yahoo account, create an app password and paste it below."),
      "https://login.yahoo.com/account/security" },
    { "", "AOL", "aol.com", "imap.aol.com", "smtp.aol.com", 465, AppPassword, APP_PASSWORD_NOTE, nullptr },
    { "", "GMX", "gmx.net gmx.de gmx.at gmx.ch", "imap.gmx.net", "mail.gmx.net", 465, NormalPassword, nullptr, nullptr },
    { "", "GMX", "gmx.com", "imap.gmx.com", "mail.gmx.com", 465, NormalPassword, nullptr, nullptr },
    { "", "WEB.DE", "web.de", "imap.web.de", "smtp.web.de", 587, NormalPassword, nullptr, nullptr },
    { "", "Fastmail", "fastmail.com fastmail.fm", "imap.fastmail.com", "smtp.fastmail.com", 465, AppPassword, APP_PASSWORD_NOTE, nullptr },
    { "", "mailbox.org", "mailbox.org", "imap.mailbox.org", "smtp.mailbox.org", 465, NormalPassword, nullptr, nullptr },
    { "", "Posteo", "posteo.de posteo.net", "posteo.de", "posteo.de", 465, NormalPassword, nullptr, nullptr },
    { "", "Zoho", "zoho.com", "imap.zoho.com", "smtp.zoho.com", 465, NormalPassword, nullptr, nullptr },
#ifdef BREEZE_TEST
    { "", "Test", "web.test", "127.0.0.1", "127.0.0.1", 465, WebSignIn, nullptr, nullptr }
#endif
};

// Shown when BreezeMail was built without a client ID of Microsoft
static const char *const NO_CLIENT_ID = QT_TRANSLATE_NOOP("AccountStore",
    "This build of BreezeMail cannot open Outlook.com, Hotmail and Microsoft 365 accounts: it was built without a "
    "Microsoft client ID.");

// Domain that looks like a country variant of Yahoo Mail but is another company with other servers
static const char *const YAHOO_JAPAN = "yahoo.co.jp";

/*
 * Checks whether a domain belongs to a provider.
 *
 * Parameters:
 * - provider: Provider.
 * - domain: Domain in lower case.
 *
 * Returns: True when it does.
 */
static bool ownsDomain(const Provider &provider, const QString &domain)
{
    // Endings of countries only, so "live.example.com" is nobody's
    static const QRegularExpression ending(QStringLiteral("^(com|[a-z]{2}|(co|com)\\.[a-z]{2})$"));

    if (domain == QLatin1String(YAHOO_JAPAN))
    {
        return false;
    }

    for (const QString &entry : QString::fromLatin1(provider.domains_ptr).split(QLatin1Char(' ')))
    {
        if (domain == entry || (entry.endsWith(QLatin1Char('.')) && domain.startsWith(entry) && ending.match(domain.mid(entry.size())).hasMatch()))
        {
            return true;
        }
    }

    return false;
}

/*
 * Finds the provider a server belongs to.
 *
 * Parameters:
 * - imapHost: Server for reading.
 *
 * Returns: Provider, null when it is unknown.
 */
static const Provider *providerOfServer(const QString &imapHost)
{
    for (const Provider &provider : PROVIDERS)
    {
        if (imapHost.compare(QLatin1String(provider.imap_ptr), Qt::CaseInsensitive) == 0)
        {
            return &provider;
        }
    }

    return nullptr;
}

QVariantMap MailAccount::toMap() const
{
    return
    {
        { QStringLiteral("id"), id }, { QStringLiteral("name"), name }, { QStringLiteral("email"), email },
        { QStringLiteral("userName"), userName }, { QStringLiteral("savePassword"), savePassword },
        { QStringLiteral("signature"), signature }, { QStringLiteral("imapHost"), imapHost },
        { QStringLiteral("imapPort"), imapPort }, { QStringLiteral("imapSecurity"), imapSecurity },
        { QStringLiteral("smtpHost"), smtpHost }, { QStringLiteral("smtpPort"), smtpPort },
        { QStringLiteral("smtpSecurity"), smtpSecurity }
    };
}

AccountStore::AccountStore(Settings *settings_ptr)
    : m_settings_ptr(settings_ptr)
{
    QByteArray json = m_settings_ptr->encryptedValue(QString::fromLatin1(ACCOUNTS_KEY));
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    SecureMemory::wipe(json);

    for (const QJsonValue &value : array)
    {
        const QJsonObject object = value.toObject();
        MailAccount account;
        account.id = object.value(QLatin1String("id")).toString();
        account.name = object.value(QLatin1String("name")).toString();
        account.email = object.value(QLatin1String("email")).toString();
        account.userName = object.value(QLatin1String("userName")).toString();
        account.password = object.value(QLatin1String("password")).toString();
        account.savePassword = object.value(QLatin1String("savePassword")).toBool();
        account.signature = object.value(QLatin1String("signature")).toString();
        account.imapHost = object.value(QLatin1String("imapHost")).toString();
        account.imapPort = object.value(QLatin1String("imapPort")).toInt(993);
        account.imapSecurity = object.value(QLatin1String("imapSecurity")).toInt();
        account.smtpHost = object.value(QLatin1String("smtpHost")).toString();
        account.smtpPort = object.value(QLatin1String("smtpPort")).toInt(465);
        account.smtpSecurity = object.value(QLatin1String("smtpSecurity")).toInt();

        if (!account.id.isEmpty())
        {
            m_accounts.append(account);
        }
    }
}

const QList<MailAccount> &AccountStore::accounts() const
{
    return m_accounts;
}

MailAccount AccountStore::find(const QString &id) const
{
    for (const MailAccount &account : m_accounts)
    {
        if (account.id == id)
        {
            return account;
        }
    }

    return MailAccount();
}

bool AccountStore::save(const MailAccount &account)
{
    MailAccount stored = account;

    // A password the user does not want to keep never reaches the disk
    if (!stored.savePassword)
    {
        stored.password.clear();
    }

    for (MailAccount &existing : m_accounts)
    {
        if (existing.id == stored.id)
        {
            existing = stored;

            return write();
        }
    }

    m_accounts.append(stored);

    return write();
}

void AccountStore::remove(const QString &id)
{
    m_accounts.removeIf([&id](const MailAccount &account)
    {
        return account.id == id;
    });
    write();
}

QVariantList AccountStore::providers()
{
    QVariantList result;

    for (const Provider &provider : PROVIDERS)
    {
        if (provider.id_ptr[0] != '\0')
        {
            result.append(QVariantMap { { QStringLiteral("id"), QString::fromLatin1(provider.id_ptr) },
                                        { QStringLiteral("name"), QString::fromLatin1(provider.name_ptr) } });
        }
    }

    return result;
}

QVariantMap AccountStore::suggest(const QString &email, const QString &providerId)
{
    const QString domain = email.section(QLatin1Char('@'), 1).trimmed().toLower();
    const Provider *found_ptr = nullptr;

    // The address decides; the chosen provider counts for addresses with an own domain
    for (const Provider &provider : PROVIDERS)
    {
        if (ownsDomain(provider, domain))
        {
            found_ptr = &provider;
        }
    }

    for (const Provider &provider : PROVIDERS)
    {
        if (found_ptr == nullptr && !providerId.isEmpty() && providerId == QLatin1String(provider.id_ptr))
        {
            found_ptr = &provider;
        }
    }

    if (found_ptr == nullptr && domain.isEmpty())
    {
        return QVariantMap();
    }

    QVariantMap result;
    result[QStringLiteral("imapPort")] = 993;
    result[QStringLiteral("imapSecurity")] = static_cast<int>(MailAccount::Tls);
    result[QStringLiteral("smtpPort")] = 465;
    result[QStringLiteral("smtpSecurity")] = static_cast<int>(MailAccount::Tls);

    if (found_ptr == nullptr)
    {
        result[QStringLiteral("imapHost")] = QStringLiteral("imap.") + domain;
        result[QStringLiteral("smtpHost")] = QStringLiteral("smtp.") + domain;

        return result;
    }

    result[QStringLiteral("provider")] = QString::fromLatin1(found_ptr->id_ptr);
    result[QStringLiteral("imapHost")] = QString::fromLatin1(found_ptr->imap_ptr);
    result[QStringLiteral("smtpHost")] = QString::fromLatin1(found_ptr->smtp_ptr);
    result[QStringLiteral("smtpPort")] = found_ptr->smtpPort;
    result[QStringLiteral("smtpSecurity")] = static_cast<int>(found_ptr->smtpPort == 587 ? MailAccount::StartTls : MailAccount::Tls);
    result[QStringLiteral("appPassword")] = found_ptr->signIn == AppPassword;
    result[QStringLiteral("webSignIn")] = found_ptr->signIn == WebSignIn;
    const QString reason = obstacle(result[QStringLiteral("imapHost")].toString());
    result[QStringLiteral("unsupported")] = !reason.isEmpty();
    result[QStringLiteral("note")] = !reason.isEmpty() ? reason
        : (found_ptr->note_ptr == nullptr ? QString() : QCoreApplication::translate("AccountStore", found_ptr->note_ptr));
    result[QStringLiteral("page")] = reason.isEmpty() ? QString::fromLatin1(found_ptr->page_ptr) : QString();

    return result;
}

QString AccountStore::obstacle(const QString &imapHost)
{
    return usesWebSignIn(imapHost) && !MicrosoftSignIn::isAvailable() ? QCoreApplication::translate("AccountStore", NO_CLIENT_ID) : QString();
}

bool AccountStore::usesWebSignIn(const QString &imapHost)
{
    const Provider *provider_ptr = providerOfServer(imapHost);

    return provider_ptr != nullptr && provider_ptr->signIn == WebSignIn;
}

QString AccountStore::cleanPassword(const QString &imapHost, const QString &password)
{
    const Provider *provider_ptr = providerOfServer(imapHost);
    QString result = password;

    if (provider_ptr != nullptr && provider_ptr->signIn == AppPassword)
    {
        // Pasted text may contain spaces that do not look like one, too
        result.removeIf([](QChar character)
        {
            return character.isSpace();
        });
    }

    return result;
}

bool AccountStore::write()
{
    QJsonArray array;

    for (const MailAccount &account : std::as_const(m_accounts))
    {
        QJsonObject object = QJsonObject::fromVariantMap(account.toMap());

        if (account.savePassword)
        {
            object[QLatin1String("password")] = account.password;
        }

        array.append(object);
    }

    QByteArray json = array.isEmpty() ? QByteArray() : QJsonDocument(array).toJson(QJsonDocument::Compact);
    const bool done = m_settings_ptr->setEncryptedValue(QString::fromLatin1(ACCOUNTS_KEY), json);
    SecureMemory::wipe(json);

    return done;
}
