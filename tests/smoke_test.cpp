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
    std::printf("smoke test passed\n");
    return 0;
}
