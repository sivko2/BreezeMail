#include "AppInfo.h"

#include "breezemail_buildrun.h"

#include <QDate>

/*
 * Creates the information object.
 *
 * Parameters:
 * - parent_ptr: Owning QObject.
 */
AppInfo::AppInfo(QObject *parent_ptr)
    : QObject(parent_ptr)
{
}

/*
 * Returns: Short application name ("BreezeMail").
 */
QString AppInfo::name() const
{
    return QStringLiteral("BreezeMail");
}

/*
 * Returns: Product name ("BreezeMail - Private Email Client").
 */
QString AppInfo::productName() const
{
    return QStringLiteral("BreezeMail - Private Email Client");
}

/*
 * Returns: Version text "[MAJOR].[MINOR]-b[BUILDRUN]".
 */
QString AppInfo::version() const
{
    return QStringLiteral("%1.%2-b%3").arg(BREEZE_VERSION_MAJOR).arg(BREEZE_VERSION_MINOR).arg(BREEZE_BUILDRUN);
}

/*
 * Returns: Title "BreezeMail - Private Email Client v[MAJOR].[MINOR]-b[BUILDRUN]".
 */
QString AppInfo::fullTitle() const
{
    return productName() + QStringLiteral(" v") + version();
}

/*
 * Returns: Company name.
 */
QString AppInfo::company() const
{
    return QStringLiteral("Pronic Apps, Roman Verhovšek s.p.");
}

/*
 * Returns: Copyright line.
 */
QString AppInfo::copyright() const
{
    return tr("Copyright © %1 %2 All rights reserved.").arg(QDate::currentDate().year()).arg(company());
}

/*
 * Returns: Version of the Qt run-time.
 */
QString AppInfo::qtVersion() const
{
    return QString::fromLatin1(qVersion());
}

/*
 * Returns: Meaning of the name BreezeMail.
 */
QString AppInfo::tagline() const
{
    return tr("Weightless in motion. Unbroken in privacy.");
}

/*
 * Returns: Build run number.
 */
int AppInfo::buildRun() const
{
    return BREEZE_BUILDRUN;
}
