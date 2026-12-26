#include "ScanDocument.h"

#include <QBuffer>
#include <QImage>

// Quality of the JPEG pictures: text stays sharp and a page stays small enough for a mail
static const int JPEG_QUALITY = 80;
// Points per inch, the unit of PDF
static const double POINTS_PER_INCH = 72.0;
// Objects of a PDF document for every page: page, picture and drawing commands
static const int OBJECTS_PER_PAGE = 3;
// Number of the first object of the first page; 1 is the catalog and 2 the list of pages
static const int FIRST_PAGE_OBJECT = 3;

ScanPage ScanDocument::page(const QImage &image, int dpi)
{
    ScanPage result;

    if (image.isNull() || dpi <= 0)
    {
        return result;
    }

    result.gray = image.isGrayscale();
    const QImage picture = image.convertToFormat(result.gray ? QImage::Format_Grayscale8 : QImage::Format_RGB888);
    QBuffer buffer(&result.jpeg);
    buffer.open(QIODevice::WriteOnly);

    if (!picture.save(&buffer, "JPG", JPEG_QUALITY))
    {
        return ScanPage();
    }

    result.width = picture.width();
    result.height = picture.height();
    result.dpi = dpi;

    return result;
}

QByteArray ScanDocument::toPdf(const QList<ScanPage> &pages)
{
    if (pages.isEmpty())
    {
        return QByteArray();
    }

    QByteArray pdf = "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n";
    QList<qsizetype> offsets;
    const auto begin = [&pdf, &offsets]()
    {
        offsets.append(pdf.size());
        pdf += QByteArray::number(offsets.size()) + " 0 obj\n";
    };

    begin();
    pdf += "<< /Type /Catalog /Pages 2 0 R >>\nendobj\n";
    begin();
    pdf += "<< /Type /Pages /Count " + QByteArray::number(pages.size()) + " /Kids [";

    for (qsizetype i = 0; i < pages.size(); ++i)
    {
        pdf += ' ' + QByteArray::number(FIRST_PAGE_OBJECT + i * OBJECTS_PER_PAGE) + " 0 R";
    }

    pdf += " ] >>\nendobj\n";

    for (const ScanPage &page : pages)
    {
        const QByteArray width = QByteArray::number(page.width * POINTS_PER_INCH / page.dpi, 'f', 2);
        const QByteArray height = QByteArray::number(page.height * POINTS_PER_INCH / page.dpi, 'f', 2);
        const QByteArray drawing = "q " + width + " 0 0 " + height + " 0 0 cm /Scan Do Q";

        begin();
        const qsizetype number = offsets.size();
        pdf += "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 " + width + ' ' + height + "] /Resources << /XObject << /Scan "
            + QByteArray::number(number + 1) + " 0 R >> >> /Contents " + QByteArray::number(number + 2) + " 0 R >>\nendobj\n";
        begin();
        pdf += "<< /Type /XObject /Subtype /Image /Width " + QByteArray::number(page.width) + " /Height " + QByteArray::number(page.height)
            + " /ColorSpace " + (page.gray ? "/DeviceGray" : "/DeviceRGB") + " /BitsPerComponent 8 /Filter /DCTDecode /Length "
            + QByteArray::number(page.jpeg.size()) + " >>\nstream\n";
        pdf += page.jpeg;
        pdf += "\nendstream\nendobj\n";
        begin();
        pdf += "<< /Length " + QByteArray::number(drawing.size()) + " >>\nstream\n" + drawing + "\nendstream\nendobj\n";
    }

    const qsizetype table = pdf.size();
    const QByteArray count = QByteArray::number(offsets.size() + 1);
    pdf += "xref\n0 " + count + "\n0000000000 65535 f \n";

    for (qsizetype offset : std::as_const(offsets))
    {
        pdf += QByteArray::number(offset).rightJustified(10, '0') + " 00000 n \n";
    }

    pdf += "trailer\n<< /Size " + count + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(table) + "\n%%EOF\n";

    return pdf;
}
