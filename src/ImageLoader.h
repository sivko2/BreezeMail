#pragma once

#include "DohResolver.h"
#include "RequestFilter.h"
#include "Settings.h"

#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>

// Loads the remote pictures of one mail after the user allowed it. Every mail gets its own
// loader, so nothing (connections, cookies) links two mails. Requests are https only, carry
// no cookies, no referrer and a uniform program name, use the selected route, and never go
// to trackers or into the local network.
class ImageLoader : public QObject
{
    Q_OBJECT

public:
    /*
     * Creates a loader.
     *
     * Parameters:
     * - settings_ptr: Route.
     * - resolver_ptr: DNS over HTTPS.
     * - filter_ptr: Hosts that are never contacted.
     * - parent_ptr: Owning QObject.
     */
    ImageLoader(Settings *settings_ptr, DohResolver *resolver_ptr, const RequestFilter *filter_ptr, QObject *parent_ptr = nullptr);

    /*
     * Loads pictures; finished() is emitted once after the last one.
     *
     * Parameters:
     * - urls: https addresses.
     */
    void load(const QStringList &urls);

signals:
    // Encoded pictures by address; failed ones are missing
    void finished(const QHash<QString, QByteArray> &images);

private:
    /*
     * Resolves the host of an address and requests it.
     *
     * Parameters:
     * - original: Address in the mail.
     * - url: Address to request (differs after a redirect).
     * - redirects: Number of redirects so far.
     */
    void request(const QString &original, const QUrl &url, int redirects);

    /*
     * Sends a request.
     *
     * Parameters:
     * - original: Address in the mail.
     * - url: Address to request.
     * - address: IP address of the host, empty when the proxy resolves it.
     * - redirects: Number of redirects so far.
     */
    void get(const QString &original, const QUrl &url, const QString &address, int redirects);

    /*
     * Counts a finished picture and starts the next ones.
     */
    void done();

    // Route
    Settings *m_settings_ptr;
    // DNS over HTTPS
    DohResolver *m_resolver_ptr;
    // Hosts that are never contacted
    const RequestFilter *m_filter_ptr;
    // Connections of this mail
    QNetworkAccessManager m_network;
    // Addresses waiting
    QStringList m_waiting;
    // Number of running requests
    int m_running;
    // Loaded pictures
    QHash<QString, QByteArray> m_images;
};
