#pragma once

#include <QByteArray>
#include <QList>

class QImage;

// One scanned page, compressed as JPEG picture
struct ScanPage
{
    // JPEG data
    QByteArray jpeg;
    // Width in pixels
    int width = 0;
    // Height in pixels
    int height = 0;
    // True for shades of gray, false for colours
    bool gray = false;
    // Resolution in dots per inch
    int dpi = 300;
};

// Builds the PDF document of scanned pages. Unlike Qt's PDF writer it names neither the
// program nor the time (with time zone) in the document.
namespace ScanDocument
{
    /*
     * Compresses a picture of a scanner.
     *
     * Parameters:
     * - image: Picture.
     * - dpi: Resolution in dots per inch.
     *
     * Returns: Page, with empty data when the picture cannot be used.
     */
    ScanPage page(const QImage &image, int dpi);

    /*
     * Builds a PDF document with one picture per page, in the size of the paper.
     *
     * Parameters:
     * - pages: Pages in their order.
     *
     * Returns: PDF document, empty when there is no page.
     */
    QByteArray toPdf(const QList<ScanPage> &pages);
}
