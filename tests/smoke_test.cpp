// Minimal automated check: open a tiny PDF (xref intentionally absent; MuPDF repairs it),
// render page 1, and find the word "Hello".
#include "pdf_document.h"
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <cstdio>

static const char* kPdf =
"%PDF-1.4\n"
"1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n"
"2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n"
"3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 200]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>endobj\n"
"4 0 obj<</Length 44>>stream\nBT /F1 24 Tf 20 100 Td (Hello World) Tj ET\nendstream endobj\n"
"5 0 obj<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>endobj\n"
"trailer<</Root 1 0 R/Size 6>>\n%%EOF\n";

#define CHECK(c) do { if (!(c)) { std::printf("FAIL: %s (line %d)\n", #c, __LINE__); return 1; } } while (0)

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const QString path = QDir::temp().filePath("acrobatx_smoke.pdf");
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly));
    f.write(kPdf); f.close();

    PdfDocument doc;
    CHECK(doc.open(path) == PdfDocument::OpenResult::Ok);
    CHECK(doc.pageCount() == 1);
    const QImage img = doc.render(0, 1.0, 0);
    CHECK(!img.isNull() && img.width() == 300 && img.height() == 200);
    CHECK(!doc.search(0, "Hello").isEmpty());
    CHECK(doc.search(0, "Nonexistent").isEmpty());
    const QImage rot = doc.render(0, 1.0, 90);
    CHECK(rot.width() == 200 && rot.height() == 300);

    // text selection / copy (whole page) and line snippet for the search hit
    const QString all = doc.selectionText(0, QPointF(-1e5, -1e5), QPointF(1e5, 1e5));
    CHECK(all.contains("Hello World"));
    CHECK(!doc.selectionQuads(0, QPointF(-1e5, -1e5), QPointF(1e5, 1e5)).isEmpty());
    const QVector<QRectF> hits = doc.search(0, "World");
    CHECK(!hits.isEmpty());
    CHECK(doc.lineTextAt(0, hits[0]).contains("Hello World"));
    // word snapping around a point inside "World"
    QPointF a = hits[0].center(), b = hits[0].center();
    doc.snapSelection(0, a, b, PdfDocument::SnapWords);
    CHECK(doc.selectionText(0, a, b).contains("World"));
    // coordinate round trip (rotated + scaled)
    const QPointF dev = doc.toDevicePoint(0, QPointF(50, 60), 2.0, 90);
    const QPointF back = doc.toPdfPoint(0, dev, 2.0, 90);
    CHECK(qAbs(back.x() - 50) < 0.01 && qAbs(back.y() - 60) < 0.01);
    // outline must not crash on a document without bookmarks
    CHECK(doc.outline().isEmpty());
    std::printf("smoke test passed\n");
    return 0;
}
