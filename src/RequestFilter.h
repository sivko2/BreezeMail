#pragma once

#include <QHash>
#include <QString>

// Declarative filter for pictures in mails: hosts of trackers, ad servers and
// malware are never contacted, also not for trusted senders. The list is
// compiled into BreezeMail (resources/filters) and never downloaded.
class RequestFilter
{
public:
    /*
     * Loads the built-in filter list.
     */
    RequestFilter();

    /*
     * Finds the category of a host. Sub-domains match their listed parent domain.
     *
     * Parameters:
     * - host: Host name.
     *
     * Returns: Category of the list entry, empty when the host is not listed.
     */
    QString category(const QString &host) const;

    /*
     * Returns: Number of rules.
     */
    int ruleCount() const;

private:
    // Blocked domains mapped to their category
    QHash<QString, QString> m_blocked;
};
