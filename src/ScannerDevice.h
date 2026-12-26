#pragma once

#include "ScanDocument.h"

#include <QList>
#include <QString>

#include <atomic>

// Scanner known to Windows
struct ScannerInfo
{
    // Identifier of Windows
    QString id;
    // Name shown to the user
    QString name;
};

// Work for a scanner. It runs in its own thread, because scanners are slow
struct ScanJob
{
    // Where the paper is
    enum Source
    {
        Automatic = 0,   // Document feeder when there is paper in it, otherwise the glass
        Glass = 1,       // Flatbed
        Feeder = 2       // Document feeder, all pages
    };

    // Scanner; empty to look for scanners only
    QString deviceId;
    // Where the paper is (see Source)
    int source = Automatic;
    // True for colours, false for shades of gray
    bool color = true;
    // Wanted resolution in dots per inch
    int dpi = 300;
    // Only apply the settings and do not scan (for tests)
    bool prepareOnly = false;
    // Set by the user interface to stop
    std::atomic_bool cancelled = false;

    // Result: scanners
    QList<ScannerInfo> devices;
    // Result: pages
    QList<ScanPage> pages;
    // Result: error text, empty on success
    QString error;
};

// Talks to scanners through Windows Image Acquisition (WIA 2.0). Pages are received into
// memory; BreezeMail writes no file.
namespace ScannerDevice
{
    /*
     * Looks for scanners, or scans with the one of the job. Blocks until it is done.
     *
     * Parameters:
     * - job: Work and result.
     */
    void run(ScanJob &job);
}
