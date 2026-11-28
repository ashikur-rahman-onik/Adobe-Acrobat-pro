#include "pdf_document.h"
#include <cstring>

// NOTE: MuPDF's fz_try/fz_catch use setjmp/longjmp. Keep objects with destructors
// (QString, QImage, QVector...) OUT of fz_try blocks; use raw types only inside.

PdfDocument::PdfDocument()
{
    // 64 MB store limit keeps MuPDF's internal cache small for 4 GB machines.
    m_ctx = fz_new_context(nullptr, nullptr, 64u << 20);
    if (m_ctx) {
        fz_try(m_ctx) { fz_register_document_handlers(m_ctx); }
        fz_catch(m_ctx) {}
    }
}

PdfDocument::~PdfDocument()
{
    if (m_doc) fz_drop_document(m_ctx, m_doc);
    if (m_ctx) fz_drop_context(m_ctx);
}

PdfDocument::OpenResult PdfDocument::open(const QString& path)
{
    if (!m_ctx) return OpenResult::Failed;
    const QByteArray utf8 = path.toUtf8();
    const char* cpath = utf8.constData();
    fz_document* doc = nullptr;
    int needs = 0;
    fz_try(m_ctx) {
        doc = fz_open_document(m_ctx, cpath);
        needs = fz_needs_password(m_ctx, doc);
    }
    fz_catch(m_ctx) { doc = nullptr; }
    if (!doc) return OpenResult::Failed;
    if (m_doc) fz_drop_document(m_ctx, m_doc);
    m_doc = doc;
    m_bounds.clear();
    if (needs) return OpenResult::NeedsPassword;
    return loadBounds() ? OpenResult::Ok : OpenResult::Failed;
}

bool PdfDocument::authenticate(const QString& password)
{
    if (!m_doc) return false;
    const QByteArray pw = password.toUtf8();
    int ok = 0;
    fz_try(m_ctx) { ok = fz_authenticate_password(m_ctx, m_doc, pw.constData()); }
    fz_catch(m_ctx) { ok = 0; }
    return ok && loadBounds();
}

bool PdfDocument::loadBounds()
{
    int n = 0;
    fz_try(m_ctx) { n = fz_count_pages(m_ctx, m_doc); }
    fz_catch(m_ctx) { n = 0; }
    if (n <= 0) return false;
    m_bounds.resize(n);
    for (int i = 0; i < n; ++i) {
        fz_rect r = fz_empty_rect;
        fz_page* page = nullptr;
        fz_try(m_ctx) {
            page = fz_load_page(m_ctx, m_doc, i);
            r = fz_bound_page(m_ctx, page);
        }
        fz_always(m_ctx) { if (page) fz_drop_page(m_ctx, page); }
        fz_catch(m_ctx) { r = fz_make_rect(0, 0, 595, 842); }  // fallback A4 for broken pages
        m_bounds[i] = QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
    }
    return true;
}

fz_matrix PdfDocument::pageMatrix(int page, double scale, int rotation) const
{
    const QRectF b = m_bounds.value(page);
    fz_matrix m = fz_concat(fz_rotate(float(rotation)), fz_scale(float(scale), float(scale)));
    fz_rect r = fz_transform_rect(fz_make_rect(float(b.left()), float(b.top()),
                                               float(b.right()), float(b.bottom())), m);
    return fz_concat(m, fz_translate(-r.x0, -r.y0));   // page occupies (0,0)-(w,h)
}

QSizeF PdfDocument::deviceSize(int page, double scale, int rotation) const
{
    if (page < 0 || page >= m_bounds.size()) return QSizeF(1, 1);
    const QRectF b = m_bounds[page];
    fz_matrix m = fz_concat(fz_rotate(float(rotation)), fz_scale(float(scale), float(scale)));
    fz_rect r = fz_transform_rect(fz_make_rect(float(b.left()), float(b.top()),
                                               float(b.right()), float(b.bottom())), m);
    return QSizeF(r.x1 - r.x0, r.y1 - r.y0);
}

QRectF PdfDocument::toDevice(int page, const QRectF& pdfRect, double scale, int rotation) const
{
    fz_matrix m = pageMatrix(page, scale, rotation);
    fz_rect r = fz_transform_rect(fz_make_rect(float(pdfRect.left()), float(pdfRect.top()),
                                               float(pdfRect.right()), float(pdfRect.bottom())), m);
    return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
}

QImage PdfDocument::render(int page, double scale, int rotation, const QRect& clip)
{
    if (!m_doc || page < 0 || page >= m_bounds.size()) return QImage();
    const QSizeF full = deviceSize(page, scale, rotation);
    QRect area = clip.isNull() ? QRect(0, 0, qCeil(full.width()), qCeil(full.height()))
                               : clip.intersected(QRect(0, 0, qCeil(full.width()), qCeil(full.height())));
    if (area.isEmpty()) return QImage();

    const fz_matrix ctm = pageMatrix(page, scale, rotation);
    const fz_irect bbox = fz_make_irect(area.left(), area.top(), area.right() + 1, area.bottom() + 1);

    fz_page* pg = nullptr;
    fz_pixmap* pix = nullptr;
    fz_device* dev = nullptr;
    bool ok = false;
    fz_try(m_ctx) {
        pg = fz_load_page(m_ctx, m_doc, page);
        pix = fz_new_pixmap_with_bbox(m_ctx, fz_device_rgb(m_ctx), bbox, nullptr, 1);
        fz_clear_pixmap_with_value(m_ctx, pix, 0xff);
        dev = fz_new_draw_device(m_ctx, fz_identity, pix);
        fz_run_page(m_ctx, pg, dev, ctm, nullptr);
        fz_close_device(m_ctx, dev);
        ok = true;
    }
    fz_always(m_ctx) {
        if (dev) fz_drop_device(m_ctx, dev);
        if (pg) fz_drop_page(m_ctx, pg);
    }
    fz_catch(m_ctx) { ok = false; }

    QImage out;
    if (ok && pix) {
        const int w = fz_pixmap_width(m_ctx, pix), h = fz_pixmap_height(m_ctx, pix);
        const int stride = fz_pixmap_stride(m_ctx, pix);
        const unsigned char* src = fz_pixmap_samples(m_ctx, pix);
        out = QImage(w, h, QImage::Format_RGBX8888);
        for (int y = 0; y < h; ++y)
            memcpy(out.scanLine(y), src + size_t(y) * stride, size_t(w) * 4);
    }
    if (pix) fz_drop_pixmap(m_ctx, pix);
    return out;
}

QVector<QRectF> PdfDocument::search(int page, const QString& needle)
{
    QVector<QRectF> res;
    if (!m_doc || needle.isEmpty() || page < 0 || page >= m_bounds.size()) return res;
    const QByteArray n = needle.toUtf8();
    constexpr int kMax = 512;
    fz_quad hits[kMax];
    int count = 0;
    fz_try(m_ctx) {
        // MuPDF 1.24 signature: (ctx, doc, number, needle, int* hit_mark, fz_quad* hits, int max)
        count = fz_search_page_number(m_ctx, m_doc, page, n.constData(), nullptr, hits, kMax);
    }
    fz_catch(m_ctx) { count = 0; }
    for (int i = 0; i < count; ++i) {
        fz_rect r = fz_rect_from_quad(hits[i]);
        res.push_back(QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0));
    }
    return res;
}
