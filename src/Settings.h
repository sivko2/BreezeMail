#pragma once

#include <QNetworkProxy>
#include <QObject>
#include <QSettings>
#include <QSize>
#include <QStringList>
#include <QUrl>

// Command line switch of a start by Windows at login: BreezeMail stays in the tray
inline constexpr const char *TRAY_SWITCH = "--tray";

// User settings stored in the registry under HKCU\Software\BreezeMail\BreezeMail.
// Every change is written immediately and announced through a signal, so the background
// functionality (connections, resolver, pictures) picks it up at once. Accounts and
// contacts are stored through the encrypted values (Windows DPAPI). Mails never are.
class Settings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY startAtLoginChanged)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QStringList languageCodes READ languageCodes CONSTANT)
    Q_PROPERTY(QStringList languageNames READ languageNames CONSTANT)
    Q_PROPERTY(bool darkMode READ darkMode WRITE setDarkMode NOTIFY changed)
    Q_PROPERTY(int route READ route WRITE setRoute NOTIFY routeChanged)
    Q_PROPERTY(QString socksHost READ socksHost WRITE setSocksHost NOTIFY routeChanged)
    Q_PROPERTY(int socksPort READ socksPort WRITE setSocksPort NOTIFY routeChanged)
    Q_PROPERTY(int dohProvider READ dohProvider WRITE setDohProvider NOTIFY routeChanged)
    Q_PROPERTY(bool strictTls13 READ strictTls13 WRITE setStrictTls13 NOTIFY routeChanged)
    Q_PROPERTY(bool blockRemoteContent READ blockRemoteContent WRITE setBlockRemoteContent NOTIFY changed)
    Q_PROPERTY(int checkMinutes READ checkMinutes WRITE setCheckMinutes NOTIFY checkMinutesChanged)
    Q_PROPERTY(int labelEngine READ labelEngine WRITE setLabelEngine NOTIFY labelEngineChanged)
    Q_PROPERTY(QStringList labelEngineNames READ labelEngineNames NOTIFY languageChanged)
    Q_PROPERTY(QSize mainWindowSize READ mainWindowSize WRITE setMainWindowSize NOTIFY changed)
    Q_PROPERTY(bool mainWindowMaximized READ mainWindowMaximized WRITE setMainWindowMaximized NOTIFY changed)
    Q_PROPERTY(QStringList dohProviderNames READ dohProviderNames CONSTANT)
    Q_PROPERTY(QStringList routeNames READ routeNames NOTIFY languageChanged)

public:
    // Ways to reach the mail servers
    enum Route
    {
        RouteDirect = 0,       // Direct connections, DNS over HTTPS
        RouteTorBrowser = 1,   // Tor Browser SOCKS5 port 127.0.0.1:9150
        RouteTorService = 2,   // Tor service SOCKS5 port 127.0.0.1:9050
        RouteCustomSocks = 3   // User defined SOCKS5 proxy
    };
    Q_ENUM(Route)

    // Language models that label mails
    enum LabelEngine
    {
        LabelOff = 0,      // No labels, no mail leaves BreezeMail
        LabelClaude = 1,   // Claude of Anthropic
        LabelOpenAi = 2,   // ChatGPT of OpenAI
        LabelLocal = 3,    // A model on this computer (see ModelStore)
        LabelBuiltIn = 4   // The small model that comes with BreezeMail (see LabelModel); it cannot write texts
    };
    Q_ENUM(LabelEngine)

    /*
     * Loads the settings from the registry.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit Settings(QObject *parent_ptr = nullptr);

    /*
     * Reads what Windows will do, so a change made in the Task Manager or in Windows Settings is seen.
     *
     * Returns: True when Windows starts BreezeMail after the user logs in.
     */
    bool startAtLogin() const;

    /*
     * Adds BreezeMail to the programs Windows starts after the user logs in, or removes it.
     *
     * Parameters:
     * - value: True to start BreezeMail at login.
     */
    void setStartAtLogin(bool value);

    /*
     * Corrects the entry of Windows when the program it starts is gone (BreezeMail was moved).
     */
    void repairStartAtLogin();

    /*
     * Returns: Code of the language of the user interface (e.g. "sl"). Until the user chooses one,
     * it is the language of Windows.
     */
    QString language() const;

    /*
     * Chooses the language of the user interface.
     *
     * Parameters:
     * - value: One of languageCodes; anything else is ignored.
     */
    void setLanguage(const QString &value);

    /*
     * Returns: Codes of the languages BreezeMail knows.
     */
    QStringList languageCodes() const;

    /*
     * Returns: Names of the languages, each in its own language.
     */
    QStringList languageNames() const;

    /*
     * Returns: True when the dark theme is used.
     */
    bool darkMode() const;

    /*
     * Switches the dark theme.
     *
     * Parameters:
     * - value: True for dark mode.
     */
    void setDarkMode(bool value);

    /*
     * Returns: Network route (see Route).
     */
    int route() const;

    /*
     * Selects the network route.
     *
     * Parameters:
     * - value: Route value.
     */
    void setRoute(int value);

    /*
     * Returns: Host of the custom SOCKS5 proxy.
     */
    QString socksHost() const;

    /*
     * Sets the host of the custom SOCKS5 proxy.
     *
     * Parameters:
     * - value: Host name or IP address.
     */
    void setSocksHost(const QString &value);

    /*
     * Returns: Port of the custom SOCKS5 proxy.
     */
    int socksPort() const;

    /*
     * Sets the port of the custom SOCKS5 proxy.
     *
     * Parameters:
     * - value: TCP port 1-65535.
     */
    void setSocksPort(int value);

    /*
     * Returns: Index of the DNS-over-HTTPS provider.
     */
    int dohProvider() const;

    /*
     * Selects the DNS-over-HTTPS provider.
     *
     * Parameters:
     * - value: Index into dohProviderNames.
     */
    void setDohProvider(int value);

    /*
     * Returns: True when only TLS 1.3 is accepted.
     */
    bool strictTls13() const;

    /*
     * Switches strict TLS 1.3.
     *
     * Parameters:
     * - value: True for TLS 1.3 only, false to allow TLS 1.2 too.
     */
    void setStrictTls13(bool value);

    /*
     * Returns: True when remote pictures are never loaded, also not for trusted senders.
     */
    bool blockRemoteContent() const;

    /*
     * Switches the blocking of all remote pictures.
     *
     * Parameters:
     * - value: True to refuse every remote picture.
     */
    void setBlockRemoteContent(bool value);

    /*
     * Returns: Minutes between two checks for new mail, 0 for manual checks only.
     */
    int checkMinutes() const;

    /*
     * Sets the time between two checks for new mail.
     *
     * Parameters:
     * - value: Minutes, 0 for manual checks only.
     */
    void setCheckMinutes(int value);

    /*
     * Returns: Language model that labels mails (see LabelEngine).
     */
    int labelEngine() const;

    /*
     * Chooses the language model that labels mails.
     *
     * Parameters:
     * - value: LabelEngine value.
     */
    void setLabelEngine(int value);

    /*
     * Returns: Names of the choices for labelling mails.
     */
    QStringList labelEngineNames() const;

    /*
     * Reads the API key of a service.
     *
     * Parameters:
     * - engine: LabelEngine value.
     *
     * Returns: API key, empty when there is none.
     */
    QString labelKey(int engine) const;

    /*
     * Stores the API key of a service, encrypted for the Windows account.
     *
     * Parameters:
     * - engine: LabelEngine value.
     * - key: API key, empty to remove it.
     *
     * Returns: False when the key could not be encrypted (nothing is stored then).
     */
    bool setLabelKey(int engine, const QString &key);

    /*
     * Reads the model of a service.
     *
     * Parameters:
     * - engine: LabelEngine value.
     *
     * Returns: Model, empty when labelling is off.
     */
    QString labelModel(int engine) const;

    /*
     * Stores the model of a service.
     *
     * Parameters:
     * - engine: LabelEngine value.
     * - model: Model.
     */
    void setLabelModel(int engine, const QString &model);

    /*
     * Returns: Last size of the main window (invalid until it was once stored).
     */
    QSize mainWindowSize() const;

    /*
     * Remembers the size of the main window (normal, not maximized state).
     *
     * Parameters:
     * - value: Window size in device independent pixels.
     */
    void setMainWindowSize(const QSize &value);

    /*
     * Returns: True when the main window was maximized.
     */
    bool mainWindowMaximized() const;

    /*
     * Remembers whether the main window is maximized.
     *
     * Parameters:
     * - value: True when maximized.
     */
    void setMainWindowMaximized(bool value);

    /*
     * Returns: Names of the DNS-over-HTTPS providers.
     */
    QStringList dohProviderNames() const;

    /*
     * Returns: Names of the network routes.
     */
    QStringList routeNames() const;

    /*
     * Returns: Endpoint of the selected DNS-over-HTTPS provider.
     */
    QUrl dohUrl() const;

    /*
     * Returns: SOCKS5 proxy of the selected route (it also resolves host names), or no proxy
     * for the direct route.
     */
    QNetworkProxy proxy() const;

    /*
     * Reads a value encrypted for the Windows account.
     *
     * Parameters:
     * - key: Name of the value.
     *
     * Returns: Decrypted data, empty when there is none or it cannot be decrypted.
     */
    QByteArray encryptedValue(const QString &key) const;

    /*
     * Stores a value encrypted for the Windows account.
     *
     * Parameters:
     * - key: Name of the value.
     * - data: Data to encrypt; empty removes the value.
     *
     * Returns: False when the data could not be encrypted (nothing is stored then).
     */
    bool setEncryptedValue(const QString &key, const QByteArray &data);

signals:
    // BreezeMail was added to or removed from the programs Windows starts
    void startAtLoginChanged();
    // Another language was chosen; only for Translator, which loads its texts now
    void languageChosen();
    // The language of the user interface changed and its texts are loaded
    void languageChanged();
    // A setting without effect on connections changed
    void changed();
    // The route, resolver or TLS version changed: connections have to be made anew
    void routeChanged();
    // The time between checks for new mail changed
    void checkMinutesChanged();
    // Another language model labels mails, or none
    void labelEngineChanged();

private:
    /*
     * Stores a changed setting.
     *
     * Parameters:
     * - field: Member holding the value.
     * - value: New value.
     * - key_ptr: Name in the registry.
     *
     * Returns: True when the value changed.
     */
    template <typename T>
    bool store(T &field, const T &value, const char *key_ptr);

    // Registry access
    QSettings m_store;
    // Language of the user interface
    QString m_language;
    // Dark theme
    bool m_darkMode;
    // Network route
    int m_route;
    // Host of the custom SOCKS5 proxy
    QString m_socksHost;
    // Port of the custom SOCKS5 proxy
    int m_socksPort;
    // DNS-over-HTTPS provider
    int m_dohProvider;
    // Only TLS 1.3
    bool m_strictTls13;
    // No remote pictures at all
    bool m_blockRemoteContent;
    // Minutes between checks for new mail
    int m_checkMinutes;
    // Language model that labels mails
    int m_labelEngine;
    // Last size of the main window
    QSize m_mainWindowSize;
    // Main window was maximized
    bool m_mainWindowMaximized;
};
