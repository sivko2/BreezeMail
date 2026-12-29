#include "Settings.h"

#include "SecureMemory.h"
#include "Translator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

#include <windows.h>
#include <wincrypt.h>

// Registry location of the settings
#ifdef BREEZE_TEST
static const char *const SETTINGS_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMailTest\\BreezeMail";
#else
static const char *const SETTINGS_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMail\\BreezeMail";
#endif

// Programs Windows starts after the user logs in
#ifdef BREEZE_TEST
static const char *const RUN_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMailTest\\Run";
#else
static const char *const RUN_PATH = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
#endif

// Where the Task Manager and Windows Settings note which of these programs the user turned off
#ifdef BREEZE_TEST
static const char *const APPROVED_PATH = "HKEY_CURRENT_USER\\Software\\BreezeMailTest\\StartupApproved";
#else
static const char *const APPROVED_PATH = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
#endif

// Name of BreezeMail's value in both keys (installer/BreezeMail.iss removes them)
static const char *const RUN_NAME = "BreezeMail";
// DNS-over-HTTPS endpoints (IP literals: no plain DNS lookup is needed to reach them)
static const char *const DOH_URLS[] =
{
    "https://1.1.1.1/dns-query",
    "https://9.9.9.9/dns-query"
};

// Number of DNS-over-HTTPS providers
static const int DOH_COUNT = 2;
// Smallest window side that is remembered (smaller values are ignored)
static const int WINDOW_MIN_SIDE = 200;
// Largest window side that is remembered (larger values are ignored)
static const int WINDOW_MAX_SIDE = 16384;
// Longest time between checks for new mail, in minutes
static const int MAX_CHECK_MINUTES = 1440;

// Names of the services in the registry, by LabelEngine
static const char *const LABEL_NAMES[] = { "", "Claude", "OpenAi", "Local", "BuiltIn" };
// Models used until the user chooses another one, by LabelEngine
static const char *const LABEL_MODELS[] = { "", "claude-opus-5-6", "gpt-6.2-sol", "qwen", "" };
// Last choice for labelling mails
static const int LABEL_LAST = 4;

/*
 * Checks a window size read from the registry or reported by a window.
 *
 * Parameters:
 * - size: Size to check.
 *
 * Returns: The size when it is plausible, otherwise an invalid size.
 */
static QSize plausibleWindowSize(const QSize &size)
{
    if (size.width() < WINDOW_MIN_SIDE || size.height() < WINDOW_MIN_SIDE
        || size.width() > WINDOW_MAX_SIDE || size.height() > WINDOW_MAX_SIDE)
    {
        return QSize();
    }

    return size;
}

/*
 * Encrypts or decrypts data with the key of the Windows account.
 *
 * Parameters:
 * - input: Data.
 * - encrypt: True to encrypt, false to decrypt.
 *
 * Returns: Result, empty on failure.
 */
static QByteArray protect(const QByteArray &input, bool encrypt)
{
    DATA_BLOB source;
    source.pbData = reinterpret_cast<BYTE *>(const_cast<char *>(input.constData()));
    source.cbData = static_cast<DWORD>(input.size());
    DATA_BLOB target = { 0, nullptr };
    const BOOL done = encrypt
        ? CryptProtectData(&source, L"BreezeMail", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &target)
        : CryptUnprotectData(&source, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &target);

    if (!done)
    {
        return QByteArray();
    }

    const QByteArray output(reinterpret_cast<const char *>(target.pbData), static_cast<qsizetype>(target.cbData));
    SecureZeroMemory(target.pbData, target.cbData);
    LocalFree(target.pbData);

    return output;
}

Settings::Settings(QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_store(QString::fromLatin1(SETTINGS_PATH), QSettings::NativeFormat)
{
    // The language of Windows is not stored: until the user chooses a language, BreezeMail follows Windows
    const QString language = m_store.value(QStringLiteral("Language")).toString();
    m_language = Translator::codes().contains(language) ? language : Translator::systemLanguage();
    m_darkMode = m_store.value(QStringLiteral("DarkMode"), false).toBool();
    m_route = qBound(0, m_store.value(QStringLiteral("Route"), 0).toInt(), 3);
    m_socksHost = m_store.value(QStringLiteral("SocksHost"), QStringLiteral("127.0.0.1")).toString();
    m_socksPort = qBound(1, m_store.value(QStringLiteral("SocksPort"), 1080).toInt(), 65535);
    m_dohProvider = qBound(0, m_store.value(QStringLiteral("DohProvider"), 0).toInt(), DOH_COUNT - 1);
    m_strictTls13 = m_store.value(QStringLiteral("StrictTls13"), false).toBool();
    m_blockRemoteContent = m_store.value(QStringLiteral("BlockRemoteContent"), false).toBool();
    m_checkMinutes = qBound(0, m_store.value(QStringLiteral("CheckMinutes"), 5).toInt(), MAX_CHECK_MINUTES);
    m_labelEngine = qBound(0, m_store.value(QStringLiteral("LabelEngine"), 0).toInt(), LABEL_LAST);
    m_mainWindowSize = plausibleWindowSize(QSize(m_store.value(QStringLiteral("MainWindowWidth"), 0).toInt(),
                                                 m_store.value(QStringLiteral("MainWindowHeight"), 0).toInt()));
    m_mainWindowMaximized = m_store.value(QStringLiteral("MainWindowMaximized"), false).toBool();
}

template <typename T>
bool Settings::store(T &field, const T &value, const char *key_ptr)
{
    if (field == value)
    {
        return false;
    }

    field = value;
    m_store.setValue(QString::fromLatin1(key_ptr), value);

    return true;
}

bool Settings::startAtLogin() const
{
    const QSettings run(QString::fromLatin1(RUN_PATH), QSettings::NativeFormat);

    if (run.value(QString::fromLatin1(RUN_NAME)).toString().isEmpty())
    {
        return false;
    }

    // An odd first byte means that the user turned the program off in Windows
    const QSettings approved(QString::fromLatin1(APPROVED_PATH), QSettings::NativeFormat);
    const QByteArray state = approved.value(QString::fromLatin1(RUN_NAME)).toByteArray();

    return state.isEmpty() || (state.at(0) & 1) == 0;
}

void Settings::setStartAtLogin(bool value)
{
    if (value == startAtLogin())
    {
        return;
    }

    QSettings run(QString::fromLatin1(RUN_PATH), QSettings::NativeFormat);

    if (value)
    {
        // Quoted, because the path contains a space
        run.setValue(QString::fromLatin1(RUN_NAME), QStringLiteral("\"%1\" %2")
            .arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()), QString::fromLatin1(TRAY_SWITCH)));
    }
    else
    {
        run.remove(QString::fromLatin1(RUN_NAME));
    }

    run.sync();
    // Windows would go on ignoring an entry that was turned off there
    QSettings approved(QString::fromLatin1(APPROVED_PATH), QSettings::NativeFormat);
    approved.remove(QString::fromLatin1(RUN_NAME));
    approved.sync();
    emit startAtLoginChanged();
}

void Settings::repairStartAtLogin()
{
    const QSettings run(QString::fromLatin1(RUN_PATH), QSettings::NativeFormat);
    const QString program = run.value(QString::fromLatin1(RUN_NAME)).toString().section(QLatin1Char('"'), 1, 1);

    if (startAtLogin() && !QFileInfo::exists(program))
    {
        setStartAtLogin(false);
        setStartAtLogin(true);
    }
}

QString Settings::language() const
{
    return m_language;
}

void Settings::setLanguage(const QString &value)
{
    if (!Translator::codes().contains(value))
    {
        return;
    }

    // Also stored when Windows uses it already: from now on it is the choice of the user
    m_store.setValue(QStringLiteral("Language"), value);

    if (value != m_language)
    {
        m_language = value;
        // QML gets a signal before everybody else, so the texts must be there earlier
        emit languageChosen();
        emit languageChanged();
    }
}

QStringList Settings::languageCodes() const
{
    return Translator::codes();
}

QStringList Settings::languageNames() const
{
    return Translator::names();
}

bool Settings::darkMode() const
{
    return m_darkMode;
}

void Settings::setDarkMode(bool value)
{
    if (store(m_darkMode, value, "DarkMode"))
    {
        emit changed();
    }
}

int Settings::route() const
{
    return m_route;
}

void Settings::setRoute(int value)
{
    if (store(m_route, qBound(0, value, 3), "Route"))
    {
        emit routeChanged();
    }
}

QString Settings::socksHost() const
{
    return m_socksHost;
}

void Settings::setSocksHost(const QString &value)
{
    const QString host = value.trimmed();

    if (!host.isEmpty() && store(m_socksHost, host, "SocksHost"))
    {
        emit routeChanged();
    }
}

int Settings::socksPort() const
{
    return m_socksPort;
}

void Settings::setSocksPort(int value)
{
    if (store(m_socksPort, qBound(1, value, 65535), "SocksPort"))
    {
        emit routeChanged();
    }
}

int Settings::dohProvider() const
{
    return m_dohProvider;
}

void Settings::setDohProvider(int value)
{
    if (store(m_dohProvider, qBound(0, value, DOH_COUNT - 1), "DohProvider"))
    {
        emit routeChanged();
    }
}

bool Settings::strictTls13() const
{
    return m_strictTls13;
}

void Settings::setStrictTls13(bool value)
{
    if (store(m_strictTls13, value, "StrictTls13"))
    {
        emit routeChanged();
    }
}

bool Settings::blockRemoteContent() const
{
    return m_blockRemoteContent;
}

void Settings::setBlockRemoteContent(bool value)
{
    if (store(m_blockRemoteContent, value, "BlockRemoteContent"))
    {
        emit changed();
    }
}

int Settings::checkMinutes() const
{
    return m_checkMinutes;
}

void Settings::setCheckMinutes(int value)
{
    if (store(m_checkMinutes, qBound(0, value, MAX_CHECK_MINUTES), "CheckMinutes"))
    {
        emit checkMinutesChanged();
    }
}

int Settings::labelEngine() const
{
    return m_labelEngine;
}

void Settings::setLabelEngine(int value)
{
    if (store(m_labelEngine, qBound(0, value, LABEL_LAST), "LabelEngine"))
    {
        emit labelEngineChanged();
    }
}

QStringList Settings::labelEngineNames() const
{
    return { tr("Off"), tr("Claude (Anthropic)"), tr("ChatGPT (OpenAI)"), tr("A model on this computer"), tr("Built-in small model (fast)") };
}

QString Settings::labelKey(int engine) const
{
    if (engine <= LabelOff || engine > LABEL_LAST)
    {
        return QString();
    }

    QByteArray data = encryptedValue(QStringLiteral("LabelKey") + QLatin1String(LABEL_NAMES[engine]));
    const QString key = QString::fromUtf8(data);
    SecureMemory::wipe(data);

    return key;
}

bool Settings::setLabelKey(int engine, const QString &key)
{
    if (engine <= LabelOff || engine > LABEL_LAST)
    {
        return false;
    }

    QByteArray data = key.toUtf8();
    const bool stored = setEncryptedValue(QStringLiteral("LabelKey") + QLatin1String(LABEL_NAMES[engine]), data);
    SecureMemory::wipe(data);

    return stored;
}

QString Settings::labelModel(int engine) const
{
    if (engine <= LabelOff || engine > LABEL_LAST)
    {
        return QString();
    }

    return m_store.value(QStringLiteral("LabelModel") + QLatin1String(LABEL_NAMES[engine]), QLatin1String(LABEL_MODELS[engine])).toString();
}

void Settings::setLabelModel(int engine, const QString &model)
{
    if (engine > LabelOff && engine <= LABEL_LAST)
    {
        m_store.setValue(QStringLiteral("LabelModel") + QLatin1String(LABEL_NAMES[engine]), model);
    }
}

QSize Settings::mainWindowSize() const
{
    return m_mainWindowSize;
}

void Settings::setMainWindowSize(const QSize &value)
{
    const QSize size = plausibleWindowSize(value);

    if (!size.isValid() || size == m_mainWindowSize)
    {
        return;
    }

    m_mainWindowSize = size;
    m_store.setValue(QStringLiteral("MainWindowWidth"), size.width());
    m_store.setValue(QStringLiteral("MainWindowHeight"), size.height());
    emit changed();
}

bool Settings::mainWindowMaximized() const
{
    return m_mainWindowMaximized;
}

void Settings::setMainWindowMaximized(bool value)
{
    if (store(m_mainWindowMaximized, value, "MainWindowMaximized"))
    {
        emit changed();
    }
}

QStringList Settings::dohProviderNames() const
{
    return { QStringLiteral("Cloudflare (1.1.1.1)"), QStringLiteral("Quad9 (9.9.9.9)") };
}

QStringList Settings::routeNames() const
{
    return { tr("Direct (DNS over HTTPS)"), tr("Tor Browser (127.0.0.1:9150)"),
             tr("Tor service (127.0.0.1:9050)"), tr("Custom SOCKS5 proxy") };
}

QUrl Settings::dohUrl() const
{
    return QUrl(QString::fromLatin1(DOH_URLS[m_dohProvider]));
}

QNetworkProxy Settings::proxy() const
{
    if (m_route == RouteDirect)
    {
        return QNetworkProxy(QNetworkProxy::NoProxy);
    }

    QNetworkProxy proxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"), 9150);

    if (m_route == RouteTorService)
    {
        proxy.setPort(9050);
    }
    else if (m_route == RouteCustomSocks)
    {
        proxy.setHostName(m_socksHost);
        proxy.setPort(static_cast<quint16>(m_socksPort));
    }

    // Host names go to the proxy, never to a resolver of this computer
    proxy.setCapabilities(QNetworkProxy::TunnelingCapability | QNetworkProxy::HostNameLookupCapability);

    return proxy;
}

QByteArray Settings::encryptedValue(const QString &key) const
{
    const QByteArray stored = m_store.value(key).toByteArray();

    return stored.isEmpty() ? QByteArray() : protect(stored, false);
}

bool Settings::setEncryptedValue(const QString &key, const QByteArray &data)
{
    if (data.isEmpty())
    {
        m_store.remove(key);

        return true;
    }

    const QByteArray encrypted = protect(data, true);

    if (encrypted.isEmpty())
    {
        return false;
    }

    m_store.setValue(key, encrypted);

    return true;
}
