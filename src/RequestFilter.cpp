#include "RequestFilter.h"

#include <QFile>
#include <QTextStream>

// Built-in filter list
static const char *const BLOCKLIST_PATH = ":/qt/qml/BreezeMail/resources/filters/blocklist.txt";

/*
 * Loads the built-in filter list.
 */
RequestFilter::RequestFilter()
{
    QFile file(QString::fromLatin1(BLOCKLIST_PATH));

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        return;
    }

    QTextStream stream(&file);
    QString category = QStringLiteral("tracker");

    while (!stream.atEnd())
    {
        const QString line = stream.readLine().trimmed().toLower();

        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
        {
            continue;
        }

        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']')))
        {
            category = line.mid(1, line.size() - 2);

            continue;
        }

        m_blocked.insert(line, category);
    }
}

/*
 * Finds the category of a host. Sub-domains match their listed parent domain.
 *
 * Parameters:
 * - host: Host name.
 *
 * Returns: Category of the list entry, empty when the host is not listed.
 */
QString RequestFilter::category(const QString &host) const
{
    QString candidate = host.toLower();

    while (!candidate.isEmpty())
    {
        const auto it = m_blocked.constFind(candidate);

        if (it != m_blocked.constEnd())
        {
            return it.value();
        }

        const qsizetype dot = candidate.indexOf(QLatin1Char('.'));

        if (dot < 0)
        {
            break;
        }

        candidate = candidate.mid(dot + 1);
    }

    return QString();
}

/*
 * Returns: Number of rules.
 */
int RequestFilter::ruleCount() const
{
    return static_cast<int>(m_blocked.size());
}
