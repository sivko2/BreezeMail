#include "TrayController.h"

#include <QFont>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QScreen>
#include <QSystemTrayIcon>
#include <QTimer>

// Icon of the tray entry
static const char *const TRAY_ICON = ":/qt/qml/BreezeMail/resources/icons/breezemail.svg";
// Tooltip without unread mails
static const char *const TOOLTIP = "BreezeMail - Private Email Client";
// Sizes of the icon for all display scalings, in pixels
static const int ICON_SIZES[] = { 16, 20, 24, 32, 40, 48, 64 };
// Largest number that is written on the icon
static const int MAX_NUMBER = 99;
// Colour behind the number
static const QRgb BADGE_COLOR = 0xffd32f2f;
// Time a notification stays visible, in milliseconds
static const int NOTIFICATION_DURATION_MS = 2000;

/*
 * Creates the tray icon and its menu.
 *
 * Parameters:
 * - parent_ptr: Owning QObject.
 */
TrayController::TrayController(QObject *parent_ptr)
    : QObject(parent_ptr)
    , m_icon_ptr(new QSystemTrayIcon(QIcon(QString::fromLatin1(TRAY_ICON)), this))
    , m_menu_ptr(new QMenu())
    , m_unread(0)
    , m_notification_timer_ptr(new QTimer(this))
{
    // Windows ignores the duration given to showMessage, so the notification
    // is taken back with an empty one
    m_notification_timer_ptr->setSingleShot(true);
    m_notification_timer_ptr->setInterval(NOTIFICATION_DURATION_MS);
    connect(m_notification_timer_ptr, &QTimer::timeout, this, [this]()
    {
        m_icon_ptr->showMessage(QString(), QString(), QSystemTrayIcon::NoIcon, 0);
    });

    buildMenu();
    m_icon_ptr->setContextMenu(m_menu_ptr);
    m_icon_ptr->setToolTip(QString::fromLatin1(TOOLTIP));

    // A click on "new mail" opens the window
    connect(m_icon_ptr, &QSystemTrayIcon::messageClicked, this, &TrayController::openRequested);

    connect(m_icon_ptr, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason)
    {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
        {
            emit openRequested();
        }
    });
}

/*
 * Removes the tray icon.
 */
TrayController::~TrayController()
{
    m_icon_ptr->hide();
    delete m_menu_ptr;
}

/*
 * Shows the tray icon.
 */
void TrayController::show()
{
    m_icon_ptr->show();
}

/*
 * Shows a notification near the system tray for two seconds.
 *
 * Parameters:
 * - title: Title.
 * - text: Message.
 */
void TrayController::notify(const QString &title, const QString &text)
{
    m_icon_ptr->showMessage(title, text, m_icon_ptr->icon(), NOTIFICATION_DURATION_MS);
    m_notification_timer_ptr->start();
}

/*
 * Shows the number of unread mails on the icon and in its tooltip.
 *
 * Parameters:
 * - count: Number of unread mails; 0 shows the plain icon.
 */
void TrayController::setUnread(int count)
{
    if (count == m_unread)
    {
        return;
    }

    m_unread = count;
    m_icon_ptr->setIcon(numberedIcon(count));
    updateToolTip();
}

/*
 * Writes the menu and the tooltip again in the language of the user interface.
 */
void TrayController::retranslate()
{
    buildMenu();
    updateToolTip();
}

/*
 * Fills the menu of the icon.
 */
void TrayController::buildMenu()
{
    m_menu_ptr->clear();
    m_menu_ptr->addAction(tr("Open BreezeMail"), this, &TrayController::openRequested);
    m_menu_ptr->addAction(tr("New message"), this, &TrayController::composeRequested);
    m_menu_ptr->addAction(tr("Check for new mail"), this, &TrayController::refreshRequested);
    m_menu_ptr->addSeparator();
    m_menu_ptr->addAction(tr("Settings"), this, &TrayController::settingsRequested);
    m_menu_ptr->addAction(tr("Help"), this, &TrayController::helpRequested);
    m_menu_ptr->addAction(tr("About"), this, &TrayController::aboutRequested);
    m_menu_ptr->addSeparator();
    m_menu_ptr->addAction(tr("Exit"), this, &TrayController::exitRequested);
}

/*
 * Shows the number of unread mails in the tooltip.
 */
void TrayController::updateToolTip()
{
    m_icon_ptr->setToolTip(m_unread == 0 ? QString::fromLatin1(TOOLTIP) : tr("BreezeMail - %n unread mail(s)", "", m_unread));
}

/*
 * Returns: Part of the main screen that is free of the taskbar, where notifications appear.
 */
QRect TrayController::notificationArea() const
{
    return QGuiApplication::primaryScreen()->availableGeometry();
}

/*
 * Draws the icon with a number.
 *
 * Parameters:
 * - count: Number, 0 for the plain icon.
 *
 * Returns: Icon in all sizes Windows uses.
 */
QIcon TrayController::numberedIcon(int count)
{
    const QIcon plain(QString::fromLatin1(TRAY_ICON));

    if (count <= 0)
    {
        return plain;
    }

    const QString text = count > MAX_NUMBER ? QStringLiteral("99+") : QString::number(count);
    QIcon result;

    for (int size : ICON_SIZES)
    {
        QPixmap picture = plain.pixmap(QSize(size, size), 1.0);
        QPainter painter(&picture);
        painter.setRenderHint(QPainter::Antialiasing);

        // The tray is tiny: the badge covers most of the icon, so the number can be read
        const qreal height = size * 0.68;
        const qreal width = text.size() == 1 ? height : size;
        const QRectF badge(size - width, size - height, width, height);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(BADGE_COLOR));
        painter.drawRoundedRect(badge, height / 2, height / 2);

        QFont font(QStringLiteral("Segoe UI"));
        font.setBold(true);
        // Coloured edges would be visible in the tiny picture
        font.setStyleStrategy(QFont::NoSubpixelAntialias);
        font.setPixelSize(qMax(7, qRound(height * (text.size() == 3 ? 0.66 : 0.86))));
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(badge, Qt::AlignCenter, text);
        painter.end();
        result.addPixmap(picture);
    }

    return result;
}
