#pragma once
// Thin Qt-friendly wrapper around MuPDF. NOT thread-safe: call from the GUI thread only.
#include <QImage>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QtMath>
#include <QVector>

extern "C" {
#include <mupdf/fitz.h>
}

class PdfDocument {
public:
    enum class OpenResult { Ok, NeedsPassword, Failed };

    PdfDocument();
    ~PdfDocument();
    PdfDocument(const PdfDocument&) = delete;
    PdfDocument& operator=(const PdfDocument&) = delete;

    OpenResult open(const QString& path);
    bool authenticate(const QString& password);   // call after NeedsPassword
    bool isOpen() const { return m_doc != nullptr; }
    int pageCount() const { return m_bounds.size(); }

    // Size of a page in device pixels for a given scale (device px per PDF point) and rotation.
    QSizeF deviceSize(int page, double scale, int rotation) const;
    // Render a page. 'clip' is in device pixels of the (rotated, scaled) page; null = whole page.
    QImage render(int page, double scale, int rotation, const QRect& clip = QRect());
    // Text search on one page. Result rects are in PDF page space.
    QVector<QRectF> search(int page, const QString& needle);
    // Map a PDF-space rect into device pixels of the rotated/scaled page.
    QRectF toDevice(int page, const QRectF& pdfRect, double scale, int rotation) const;

private:
    bool loadBounds();
    fz_matrix pageMatrix(int page, double scale, int rotation) const;

    fz_context* m_ctx = nullptr;
    fz_document* m_doc = nullptr;
    QVector<QRectF> m_bounds;   // per-page bounds in PDF space
};
