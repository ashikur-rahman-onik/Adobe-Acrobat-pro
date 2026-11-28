#include "pdf_document.h"
#include <cstring>
#include <utility>
#include <vector>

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
    clearStext();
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
    clearStext();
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


// ---------------------------------------------------------------- points

QPointF PdfDocument::toDevicePoint(int page, const QPointF& pdf, double scale, int rotation) const
{
    const fz_point p = fz_transform_point(fz_make_point(float(pdf.x()), float(pdf.y())),
                                          pageMatrix(page, scale, rotation));
    return QPointF(p.x, p.y);
}

QPointF PdfDocument::toPdfPoint(int page, const QPointF& dev, double scale, int rotation) const
{
    const fz_matrix inv = fz_invert_matrix(pageMatrix(page, scale, rotation));
    const fz_point p = fz_transform_point(fz_make_point(float(dev.x()), float(dev.y())), inv);
    return QPointF(p.x, p.y);
}

// ---------------------------------------------------------------- text pages

void PdfDocument::clearStext()
{
    if (!m_ctx) return;
    for (auto it = m_stext.begin(); it != m_stext.end(); ++it)
        if (it.value()) fz_drop_stext_page(m_ctx, it.value());
    m_stext.clear();
    m_stextOrder.clear();
}

fz_stext_page* PdfDocument::stext(int page)
{
    if (!m_doc || page < 0 || page >= m_bounds.size()) return nullptr;
    auto it = m_stext.find(page);
    if (it != m_stext.end()) {
        m_stextOrder.removeOne(page);
        m_stextOrder.prepend(page);
        return it.value();
    }
    fz_page* pg = nullptr;
    fz_stext_page* st = nullptr;
    fz_try(m_ctx) {
        pg = fz_load_page(m_ctx, m_doc, page);
        st = fz_new_stext_page_from_page(m_ctx, pg, nullptr);
    }
    fz_always(m_ctx) { if (pg) fz_drop_page(m_ctx, pg); }
    fz_catch(m_ctx) { st = nullptr; }
    if (!st) return nullptr;
    m_stext.insert(page, st);
    m_stextOrder.prepend(page);
    while (m_stextOrder.size() > 12) {        // keep memory small on 4 GB machines
        const int old = m_stextOrder.takeLast();
        fz_stext_page* o = m_stext.take(old);
        if (o) fz_drop_stext_page(m_ctx, o);
    }
    return st;
}

void PdfDocument::snapSelection(int page, QPointF& a, QPointF& b, int mode)
{
    fz_stext_page* st = stext(page);
    if (!st) return;
    fz_point pa = fz_make_point(float(a.x()), float(a.y()));
    fz_point pb = fz_make_point(float(b.x()), float(b.y()));
    fz_try(m_ctx) { fz_snap_selection(m_ctx, st, &pa, &pb, mode); }
    fz_catch(m_ctx) { return; }
    a = QPointF(pa.x, pa.y);
    b = QPointF(pb.x, pb.y);
}

QString PdfDocument::selectionText(int page, const QPointF& a, const QPointF& b)
{
    fz_stext_page* st = stext(page);
    if (!st) return QString();
    const fz_point pa = fz_make_point(float(a.x()), float(a.y()));
    const fz_point pb = fz_make_point(float(b.x()), float(b.y()));
    char* s = nullptr;
    fz_try(m_ctx) { s = fz_copy_selection(m_ctx, st, pa, pb, 0); }
    fz_catch(m_ctx) { s = nullptr; }
    if (!s) return QString();
    const QString r = QString::fromUtf8(s);
    fz_free(m_ctx, s);
    return r;
}

QVector<QPolygonF> PdfDocument::selectionQuads(int page, const QPointF& a, const QPointF& b)
{
    QVector<QPolygonF> out;
    fz_stext_page* st = stext(page);
    if (!st) return out;
    const fz_point pa = fz_make_point(float(a.x()), float(a.y()));
    const fz_point pb = fz_make_point(float(b.x()), float(b.y()));
    constexpr int kMax = 2000;
    static fz_quad quads[kMax];
    int n = 0;
    fz_try(m_ctx) { n = fz_highlight_selection(m_ctx, st, pa, pb, quads, kMax); }
    fz_catch(m_ctx) { n = 0; }
    for (int i = 0; i < n; ++i) {
        const fz_quad& q = quads[i];
        QPolygonF poly;
        poly << QPointF(q.ul.x, q.ul.y) << QPointF(q.ur.x, q.ur.y)
             << QPointF(q.lr.x, q.lr.y) << QPointF(q.ll.x, q.ll.y);
        out.push_back(poly);
    }
    return out;
}

QString PdfDocument::lineTextAt(int page, const QRectF& r)
{
    fz_stext_page* st = stext(page);
    if (!st) return QString();
    fz_point a = fz_make_point(float(r.left() + 0.5), float(r.center().y()));
    fz_point b = fz_make_point(float(r.right() - 0.5), float(r.center().y()));
    char* s = nullptr;
    fz_try(m_ctx) {
        fz_snap_selection(m_ctx, st, &a, &b, FZ_SELECT_LINES);
        s = fz_copy_selection(m_ctx, st, a, b, 0);
    }
    fz_catch(m_ctx) { s = nullptr; }
    if (!s) return QString();
    QString t = QString::fromUtf8(s).simplified();
    fz_free(m_ctx, s);
    if (t.size() > 110) t = t.left(110) + QStringLiteral("\u2026");
    return t;
}

// ---------------------------------------------------------------- outline

QVector<OutlineItem> PdfDocument::outline()
{
    QVector<OutlineItem> result;
    if (!m_doc) return result;

    struct Raw { const char* title; int page; int depth; };
    std::vector<Raw> raw;
    std::vector<std::pair<fz_outline*, int>> stack;
    fz_outline* root = nullptr;

    fz_try(m_ctx) {
        root = fz_load_outline(m_ctx, m_doc);
        if (root) stack.push_back({root, 0});
        while (!stack.empty() && raw.size() < 5000) {
            const std::pair<fz_outline*, int> cur = stack.back();
            stack.pop_back();
            fz_outline* n = cur.first;
            int pageNo = -1;
            if (n->uri) {
                fz_try(m_ctx) {
                    fz_link_dest d = fz_resolve_link_dest(m_ctx, m_doc, n->uri);
                    pageNo = fz_page_number_from_location(m_ctx, m_doc, d.loc);
                }
                fz_catch(m_ctx) { pageNo = -1; }
            }
            raw.push_back({n->title, pageNo, cur.second});
            if (n->next) stack.push_back({n->next, cur.second});
            if (n->down) stack.push_back({n->down, cur.second + 1});   // popped first => pre-order
        }
    }
    fz_catch(m_ctx) {}

    for (const Raw& r : raw)
        result.push_back({QString::fromUtf8(r.title ? r.title : ""), r.page, r.depth});
    if (root) fz_drop_outline(m_ctx, root);
    return result;
}
