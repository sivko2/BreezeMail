#pragma once

#include <QIcon>
#include <QObject>
#include <QRect>

class QMenu;
class QSystemTrayIcon;
class QTimer;

// System tray icon of BreezeMail. After the intro, BreezeMail lives in the tray; the
// tray menu opens the main window, a new message and the dialogs.
class TrayController : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates the tray icon and its menu.
     *
     * Parameters:
     * - parent_ptr: Owning QObject.
     */
    explicit TrayController(QObject *parent_ptr = nullptr);

    /*
     * Removes the tray icon.
     */
    ~TrayController() override;

    /*
     * Shows the tray icon.
     */
    Q_INVOKABLE void show();

    /*
     * Shows a notification near the system tray for two seconds.
     *
     * Parameters:
     * - title: Title.
     * - text: Message.
     */
    Q_INVOKABLE void notify(const QString &title, const QString &text);

    /*
     * Shows the number of unread mails on the icon and in its tooltip.
     *
     * Parameters:
     * - count: Number of unread mails; 0 shows the plain icon.
     */
    Q_INVOKABLE void setUnread(int count);

    /*
     * Returns: Part of the main screen that is free of the taskbar, where notifications appear.
     */
    Q_INVOKABLE QRect notificationArea() const;

    /*
     * Draws the icon with a number.
     *
     * Parameters:
     * - count: Number, 0 for the plain icon.
     *
     * Returns: Icon in all sizes Windows uses.
     */
    static QIcon numberedIcon(int count);

    /*
     * Writes the menu and the tooltip again in the language of the user interface.
     */
    void retranslate();

signals:
    // The main window should be shown
    void openRequested();
    // A new mail should be written
    void composeRequested();
    // All accounts should be checked for new mail
    void refreshRequested();
    // The settings window should be shown
    void settingsRequested();
    // The help window should be shown
    void helpRequested();
    // The about dialog should be shown
    void aboutRequested();
    // The exit dialog should be shown
    void exitRequested();

private:
    /*
     * Fills the menu of the icon.
     */
    void buildMenu();

    /*
     * Shows the number of unread mails in the tooltip.
     */
    void updateToolTip();

    // Tray icon
    QSystemTrayIcon *m_icon_ptr;
    // Context menu
    QMenu *m_menu_ptr;
    // Number on the icon
    int m_unread;
    // Takes the notification back when its time is over
    QTimer *m_notification_timer_ptr;
};
