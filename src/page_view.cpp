#include "page_view.h"
#include <QApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>
#include <algorithm>

PageView::PageView(QWidget* parent) : QAbstractScrollArea(parent)
{
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);   // avoids width flicker in fit mode
    verticalScrollBar()->setSingleStep(48);
    horizontalScrollBar()->setSingleStep(48);
    viewport()->setBackgroundRole(QPalette::Dark);
    viewport()->setAutoFillBackground(false);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        viewport()->update();
        const int p = currentPage();
        if (p != m_lastEmittedPage) { m_lastEmittedPage = p; emit pageChanged(p, pageCount()); }
    });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { viewport()->update(); });
}

bool PageView::openFile(const QString& path)
{
    auto doc = std::make_unique<PdfDocument>();
    PdfDocument::OpenResult r = doc->open(path);
    if (r == PdfDocument::OpenResult::NeedsPassword) {
        r = PdfDocument::OpenResult::Failed;
        for (int attempt = 0; attempt < 3; ++attempt) {
            bool ok = false;
            const QString pw = QInputDialog::getText(this, tr("Password required"),
                tr("This PDF is password protected. Enter the password:"),
                QLineEdit::Password, QString(), &ok);
            if (!ok) return false;
            if (doc->authenticate(pw)) { r = PdfDocument::OpenResult::Ok; break; }
        }
    }
    if (r != PdfDocument::OpenResult::Ok) {
        QMessageBox::warning(this, tr("Cannot open"), tr("Could not open this PDF:\n%1").arg(path));
        return false;
    }
    m_doc = std::move(doc);
    m_path = path;
    m_cache.clear(); m_lru.clear(); m_cacheBytes = 0;
    m_hits.clear(); m_needle.clear(); m_hitPage = m_hitIdx = -1;
    m_rot = 0; m_fit = FitMode::Width;
    m_tops.clear();
    relayout();
    verticalScrollBar()->setValue(0);
    emit pageChanged(0, pageCount());
    return true;
}

int PageView::pageAtY(int y) const
{
    if (m_tops.isEmpty()) return 0;
    auto it = std::upper_bound(m_tops.begin(), m_tops.end(), y);
    return std::max(0, int(it - m_tops.begin()) - 1);
}

int PageView::currentPage() const
{
    if (m_tops.isEmpty()) return 0;
    return pageAtY(verticalScrollBar()->value() + viewport()->height() / 2);
}

void PageView::relayout()
{
    if (!m_doc || pageCount() == 0) return;
    const int vw = viewport()->width(), vh = viewport()->height();

    // Remember where we are so zooming keeps the same spot.
    int anchor = 0; double frac = 0;
    if (!m_tops.isEmpty()) {
        const int y = verticalScrollBar()->value();
        anchor = pageAtY(y);
        frac = m_h[anchor] > 0 ? double(y - m_tops[anchor]) / m_h[anchor] : 0;
    }

    if (m_fit != FitMode::None) {
        const QSizeF sz = m_doc->deviceSize(std::min(anchor, pageCount() - 1), 96.0 / 72.0, m_rot);
        double z = (vw - 2.0 * kMargin) / sz.width();
        if (m_fit == FitMode::Page) z = std::min(z, (vh - 2.0 * kMargin) / sz.height());
        m_zoom = std::clamp(z, kMinZoom, kMaxZoom);
        emit zoomChanged(m_zoom);
    }

    const int n = pageCount();
    m_tops.resize(n); m_w.resize(n); m_h.resize(n);
    int y = kMargin, maxW = 0;
    for (int i = 0; i < n; ++i) {
        const QSizeF sz = m_doc->deviceSize(i, scale(), m_rot);
        m_w[i] = std::max(1, qRound(sz.width()));
        m_h[i] = std::max(1, qRound(sz.height()));
        m_tops[i] = y;
        y += m_h[i] + kMargin;
        maxW = std::max(maxW, m_w[i]);
    }
    m_totalH = y;
    m_contentW = maxW + 2 * kMargin;

    verticalScrollBar()->setPageStep(vh);
    verticalScrollBar()->setRange(0, std::max(0, m_totalH - vh));
    horizontalScrollBar()->setPageStep(vw);
    horizontalScrollBar()->setRange(0, std::max(0, m_contentW - vw));
    verticalScrollBar()->setValue(m_tops[anchor] + int(frac * m_h[anchor]));
    viewport()->update();
}

void PageView::resizeEvent(QResizeEvent* e)
{
    QAbstractScrollArea::resizeEvent(e);
    relayout();
}

void PageView::wheelEvent(QWheelEvent* e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        e->angleDelta().y() > 0 ? zoomIn() : zoomOut();
        e->accept();
    } else {
        QAbstractScrollArea::wheelEvent(e);
    }
}

void PageView::setZoom(double z)
{
    m_fit = FitMode::None;
    m_zoom = std::clamp(z, kMinZoom, kMaxZoom);
    emit zoomChanged(m_zoom);
    relayout();
}
void PageView::zoomIn()  { setZoom(m_zoom * 1.25); }
void PageView::zoomOut() { setZoom(m_zoom / 1.25); }
void PageView::fitWidth() { m_fit = FitMode::Width; relayout(); }
void PageView::fitPage()  { m_fit = FitMode::Page;  relayout(); }

void PageView::rotateBy(int deg)
{
    m_rot = ((m_rot + deg) % 360 + 360) % 360;
    m_cache.clear(); m_lru.clear(); m_cacheBytes = 0;
    relayout();
}

void PageView::goToPage(int page)
{
    if (m_tops.isEmpty()) return;
    page = std::clamp(page, 0, pageCount() - 1);
    verticalScrollBar()->setValue(m_tops[page] - kMargin / 2);
}
void PageView::nextPage() { goToPage(currentPage() + 1); }
void PageView::prevPage() { goToPage(currentPage() - 1); }

void PageView::setCacheBudgetMB(int mb) { m_budget = qint64(std::max(32, mb)) << 20; }

QImage PageView::cachedPage(int page, double s)
{
    const QString key = QStringLiteral("%1|%2|%3").arg(page).arg(qRound(s * 10000)).arg(m_rot);
    auto it = m_cache.find(key);
    if (it != m_cache.end()) {
        m_lru.removeOne(key); m_lru.prepend(key);
        return it.value();
    }
    QImage img = m_doc->render(page, s, m_rot);
    if (img.isNull()) return img;
    m_cache.insert(key, img);
    m_lru.prepend(key);
    m_cacheBytes += img.sizeInBytes();
    while (m_cacheBytes > m_budget && m_lru.size() > 1) {
        const QString old = m_lru.takeLast();
        m_cacheBytes -= m_cache.take(old).sizeInBytes();
    }
    return img;
}

void PageView::paintEvent(QPaintEvent*)
{
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), palette().color(QPalette::Dark));
    if (!m_doc || m_tops.isEmpty()) return;

    const int vw = viewport()->width(), vh = viewport()->height();
    const int y0 = verticalScrollBar()->value(), x0 = horizontalScrollBar()->value();
    const double s = scale();
    constexpr qint64 kFullPagePixelLimit = 12ll * 1000 * 1000;   // above this, render only the visible clip

    for (int i = pageAtY(y0); i < pageCount() && m_tops[i] < y0 + vh; ++i) {
        const int left = (m_contentW > vw) ? kMargin - x0 : (vw - m_w[i]) / 2;
        const QRect pageRect(left, m_tops[i] - y0, m_w[i], m_h[i]);
        p.fillRect(pageRect, Qt::white);

        const QRect visible = pageRect.intersected(viewport()->rect());
        if (!visible.isEmpty()) {
            if (qint64(m_w[i]) * m_h[i] <= kFullPagePixelLimit) {
                const QImage img = cachedPage(i, s);
                if (!img.isNull()) p.drawImage(pageRect.topLeft(), img);
            } else {
                const QImage img = m_doc->render(i, s, m_rot, visible.translated(-pageRect.topLeft()));
                if (!img.isNull()) p.drawImage(visible.topLeft(), img);
            }
        }
        // search highlights
        if (!m_needle.isEmpty() && m_hits.contains(i)) {
            const auto& hits = m_hits[i];
            for (int k = 0; k < hits.size(); ++k) {
                QRectF r = m_doc->toDevice(i, hits[k], s, m_rot).translated(pageRect.topLeft());
                const bool cur = (i == m_hitPage && k == m_hitIdx);
                p.fillRect(r, cur ? QColor(255, 140, 0, 110) : QColor(255, 235, 0, 100));
            }
        }
        p.setPen(QColor(0, 0, 0, 70));
        p.drawRect(pageRect.adjusted(0, 0, -1, -1));
    }
}

QVector<QRectF> PageView::hitsFor(int page)
{
    auto it = m_hits.find(page);
    if (it != m_hits.end()) return it.value();
    QVector<QRectF> h = m_doc->search(page, m_needle);
    m_hits.insert(page, h);
    return h;
}

void PageView::scrollToHit(int page, const QRectF& pdfRect)
{
    const QRectF r = m_doc->toDevice(page, pdfRect, scale(), m_rot);
    verticalScrollBar()->setValue(int(m_tops[page] + r.top()) - viewport()->height() / 3);
    const int left = (m_contentW > viewport()->width()) ? kMargin : (viewport()->width() - m_w[page]) / 2;
    if (m_contentW > viewport()->width())
        horizontalScrollBar()->setValue(int(r.left()) + left - viewport()->width() / 3);
}

bool PageView::find(const QString& text, bool forward)
{
    if (!m_doc || text.isEmpty()) return false;
    const bool changed = (text != m_needle);
    if (changed) { m_needle = text; m_hits.clear(); m_hitPage = m_hitIdx = -1; }
    const int n = pageCount();
    const int startPage = (m_hitPage >= 0) ? m_hitPage : currentPage();
    const int startIdx = (m_hitPage >= 0) ? m_hitIdx : -1;
    const int dir = forward ? 1 : -1;

    QApplication::setOverrideCursor(Qt::WaitCursor);   // large docs: scan can take a moment
    bool found = false;
    for (int step = 0; step <= n && !found; ++step) {
        const int pg = ((startPage + step * dir) % n + n) % n;
        const QVector<QRectF> hits = hitsFor(pg);
        if (hits.isEmpty()) continue;
        int idx;
        if (step == 0) {
            idx = forward ? startIdx + 1 : (startIdx < 0 ? hits.size() - 1 : startIdx - 1);
            if (idx < 0 || idx >= hits.size()) continue;
        } else {
            idx = forward ? 0 : hits.size() - 1;
        }
        m_hitPage = pg; m_hitIdx = idx;
        scrollToHit(pg, hits[idx]);
        found = true;
    }
    QApplication::restoreOverrideCursor();
    viewport()->update();
    return found;
}
