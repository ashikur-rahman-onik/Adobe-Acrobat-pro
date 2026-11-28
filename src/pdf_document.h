#pragma once
// Thin Qt-friendly wrapper around MuPDF. NOT thread-safe: call from the GUI thread only.
#include <QHash>
#include <QImage>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>
#include <QtMath>

extern "C" {
#include <mupdf/fitz.h>
}

struct OutlineItem {
    QString title;
    int page;    // 0-based, -1 if unknown
    int depth;   // 0 = top level
};

class PdfDocument {
public:
    enum class OpenResult { Ok, NeedsPassword, Failed };
    enum SnapMode { SnapChars = 0, SnapWords = 1, SnapLines = 2 };

    PdfDocument();
    ~PdfDocument();
    PdfDocument(const PdfDocument&) = delete;
    PdfDocument& operator=(const PdfDocument&) = delete;

    OpenResult open(const QString& path);
    bool authenticate(const QString& password);   // call after NeedsPassword
    bool isOpen() const { return m_doc != nullptr; }
    int pageCount() const { return m_bounds.size(); }
    QRectF pageBounds(int page) const { return m_bounds.value(page); }

    // Geometry. scale = device px per PDF point.
    QSizeF deviceSize(int page, double scale, int rotation) const;
    QRectF toDevice(int page, const QRectF& pdfRect, double scale, int rotation) const;
    QPointF toDevicePoint(int page, const QPointF& pdf, double scale, int rotation) const;
    QPointF toPdfPoint(int page, const QPointF& dev, double scale, int rotation) const;

    // Rendering. 'clip' is in device pixels of the rotated/scaled page; null = whole page.
    QImage render(int page, double scale, int rotation, const QRect& clip = QRect());

    // Search (case-insensitive, MuPDF). Rects are in PDF page space.
    QVector<QRectF> search(int page, const QString& needle);
    // The text line that contains a search hit (for the results list).
    QString lineTextAt(int page, const QRectF& pdfRect);

    // Text selection, all in PDF page space. a must come before b in reading order.
    void snapSelection(int page, QPointF& a, QPointF& b, int mode);
    QString selectionText(int page, const QPointF& a, const QPointF& b);
    QVector<QPolygonF> selectionQuads(int page, const QPointF& a, const QPointF& b);

    // Bookmarks (document outline), flattened in display order.
    QVector<OutlineItem> outline();

private:
    bool loadBounds();
    fz_matrix pageMatrix(int page, double scale, int rotation) const;
    fz_stext_page* stext(int page);   // cached structured text for one page
    void clearStext();

    fz_context* m_ctx = nullptr;
    fz_document* m_doc = nullptr;
    QVector<QRectF> m_bounds;               // per-page bounds in PDF space
    QHash<int, fz_stext_page*> m_stext;     // small LRU of text pages
    QList<int> m_stextOrder;
};
