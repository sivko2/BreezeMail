#include "AttachmentOpener.h"

#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <windows.h>

#ifdef BREEZE_TEST
static const char *const FOLDER = "/BreezeMailTest/opened";
#else
// Below the local application data (installer/BreezeMail.iss removes it)
static const char *const FOLDER = "/BreezeMail/opened";
#endif

// Time between two attempts to delete a copy that a program holds, in milliseconds
static const int RETRY_MS = 15000;

/*
 * Returns: True when BreezeMail runs with administrator rights (started by the installer).
 */
static bool isElevated()
{
    HANDLE token_ptr = nullptr;

    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token_ptr))
    {
        return false;
    }

    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    const bool ok = GetTokenInformation(token_ptr, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token_ptr);

    return ok && elevation.TokenIsElevated != 0;
}

AttachmentOpener::AttachmentOpener(QObject *parent_ptr)
    : QObject(parent_ptr)
{
    m_retry.setInterval(RETRY_MS);
    connect(&m_retry, &QTimer::timeout, this, &AttachmentOpener::removeOld);
    clean();
}

QString AttachmentOpener::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String(FOLDER);
}

QString AttachmentOpener::open(const MailAttachment &attachment)
{
    const QString name = Mime::safeFileName(attachment.name);

    if (!Mime::isViewable(name))
    {
        return tr("The attachment cannot be opened.");
    }

    // A folder of its own keeps the name and never meets another copy
    const QString place = folder() + QLatin1Char('/') + QUuid::createUuid().toString(QUuid::Id128);
    const QString path = place + QLatin1Char('/') + name;
    QFile file(path);
    bool ok = QDir().mkpath(place) && file.open(QIODevice::WriteOnly) && file.write(attachment.data) == attachment.data.size();
    file.close();
    ok = ok && file.error() == QFileDevice::NoError;

    // Mark of the web: Office opens the file in its protected view. Without the mark it is not opened
    if (ok)
    {
        QFile zone(path + QStringLiteral(":Zone.Identifier"));
        const QByteArray mark("[ZoneTransfer]\r\nZoneId=3\r\n");
        ok = zone.open(QIODevice::WriteOnly) && zone.write(mark) == mark.size() && zone.flush();
    }

    // Read-only: changes would be lost with the copy, so programs ask for another place
    ok = ok && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::ReadUser);

    if (ok)
    {
        // A file of a stranger must not reach a program with administrator rights: the Windows shell opens it with the user's own
        ok = isElevated() ? QProcess::startDetached(qEnvironmentVariable("SystemRoot") + QStringLiteral("\\explorer.exe"), { QDir::toNativeSeparators(path) })
                          : QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }

    if (!ok)
    {
        m_old.append(place);
        removeOld();

        return tr("The attachment cannot be opened.");
    }

    return QString();
}

void AttachmentOpener::clean()
{
    m_old.clear();

    for (const QString &name : QDir(folder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden))
    {
        m_old.append(folder() + QLatin1Char('/') + name);
    }

    removeOld();
}

void AttachmentOpener::removeOld()
{
    QStringList left;

    for (const QString &place : std::as_const(m_old))
    {
        QDirIterator files(place, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);

        while (files.hasNext())
        {
            // Windows deletes no read-only files
            QFile::setPermissions(files.next(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser);
        }

        if (!QDir(place).removeRecursively())
        {
            left.append(place);
        }
    }

    m_old = left;
    // Only an empty folder is removed
    QDir().rmdir(folder());

    if (m_old.isEmpty())
    {
        m_retry.stop();
    }
    else
    {
        m_retry.start();
    }
}
