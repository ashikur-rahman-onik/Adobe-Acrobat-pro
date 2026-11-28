#include "page_view.h"
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCursor>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>
#include <algorithm>

static bool pointBefore(const QPointF& p, const QPointF& q)
{
    if (qAbs(p.y() - q.y()) > 2.0) return p.y() < q.y();
    return p.x() < q.x();
}

PageView::PageView(QWidget* parent) : QAbstractScrollArea(parent)
{
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);   // avoids width flicker in fit mode
    setFocusPolicy(Qt::StrongFocus);
    verticalScrollBar()->setSingleStep(48);
    horizontalScrollBar()->setSingleStep(48);
    viewport()->setBackgroundRole(QPalette::Dark);
    viewport()->setAutoFillBackground(false);
    viewport()->setMouseTracking(true);
    viewport()->setCursor(Qt::IBeamCursor);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        viewport()->update();
        const int p = currentPage();
        if (p != m_lastEmittedPage) { m_lastEmittedPage = p; emit pageChanged(p, pageCount()); }
    });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { viewport()->update(); });

    m_autoTimer.setInterval(30);
    connect(&m_autoTimer, &QTimer::timeout, this, &PageView::autoScrollTick);
    m_searchTimer.setSingleShot(true);
    connect(&m_searchTimer, &QTimer::timeout, this, &PageView::searchTick);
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
    cancelSearch();
    m_doc = std::move(doc);
    m_path = path;
    m_cache.clear(); m_lru.clear(); m_cacheBytes = 0;
    resetSearchState();
    clearSelectionInternal(false);
    m_rot = 0; m_fit = FitMode::Width;
    m_tops.clear();
    relayout();
    verticalScrollBar()->setValue(0);
    m_lastEmittedPage = 0;
    emit pageChanged(0, pageCount());
    return true;
}

// ------------------------------------------------------------------ layout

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

QRect PageView::pageRect(int i) const
{
    const int vw = viewport()->width();
    const int x0 = horizontalScrollBar()->value(), y0 = verticalScrollBar()->value();
    const int left = (m_contentW > vw) ? kMargin - x0 : (vw - m_w[i]) / 2;
    return QRect(left, m_tops[i] - y0, m_w[i], m_h[i]);
}

bool PageView::mapToPage(const QPoint& vp, bool clamp, int& page, QPointF& pdfPt) const
{
    if (!m_doc || m_tops.isEmpty()) return false;
    const int p = pageAtY(vp.y() + verticalScrollBar()->value());
    const QRect r = pageRect(p);
    if (!clamp && !r.contains(vp)) return false;
    const QPointF dev(qBound(0.0, double(vp.x() - r.left()), double(r.width())),
                      qBound(0.0, double(vp.y() - r.top()), double(r.height())));
    pdfPt = m_doc->toPdfPoint(p, dev, scale(), m_rot);
    page = p;
    return true;
}

void PageView::relayout()
{
    if (!m_doc || pageCount() == 0) return;
    const int vw = viewport()->width(), vh = viewport()->height();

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
    m_selCache.clear();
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
    m_selCache.clear();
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

void PageView::setTool(Tool t)
{
    m_tool = t;
    viewport()->setCursor(t == Tool::Hand ? Qt::OpenHandCursor : Qt::IBeamCursor);
}

// ------------------------------------------------------------------ rendering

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

void PageView::pageSelectionRange(int page, QPointF& a, QPointF& b) const
{
    a = (page == m_sel.pa) ? m_sel.a : QPointF(-1e5, -1e5);
    b = (page == m_sel.pb) ? m_sel.b : QPointF(1e5, 1e5);
}

void PageView::paintEvent(QPaintEvent*)
{
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), palette().color(QPalette::Dark));
    if (!m_doc || m_tops.isEmpty()) return;

    const int vh = viewport()->height();
    const int y0 = verticalScrollBar()->value();
    const double s = scale();
    constexpr qint64 kFullPagePixelLimit = 12ll * 1000 * 1000;   // above this, render only the visible clip

    for (int i = pageAtY(y0); i < pageCount() && m_tops[i] < y0 + vh; ++i) {
        const QRect pr = pageRect(i);
        p.fillRect(pr, Qt::white);

        const QRect visible = pr.intersected(viewport()->rect());
        if (!visible.isEmpty()) {
            if (qint64(m_w[i]) * m_h[i] <= kFullPagePixelLimit) {
                const QImage img = cachedPage(i, s);
                if (!img.isNull()) p.drawImage(pr.topLeft(), img);
            } else {
                const QImage img = m_doc->render(i, s, m_rot, visible.translated(-pr.topLeft()));
                if (!img.isNull()) p.drawImage(visible.topLeft(), img);
            }
        }

        // search highlights
        auto ph = m_pageHits.constFind(i);
        if (ph != m_pageHits.constEnd()) {
            for (int idx : ph.value()) {
                const QRectF r = m_doc->toDevice(i, m_hitList[idx].rect, s, m_rot).translated(QPointF(pr.topLeft()));
                p.fillRect(r, idx == m_curHit ? QColor(255, 140, 0, 130) : QColor(255, 235, 0, 110));
            }
        }

        // text selection
        if (m_sel.active && i >= m_sel.pa && i <= m_sel.pb) {
            auto it = m_selCache.find(i);
            if (it == m_selCache.end()) {
                QPointF a, b;
                pageSelectionRange(i, a, b);
                it = m_selCache.insert(i, m_doc->selectionQuads(i, a, b));
            }
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0, 110, 220, 90));
            for (const QPolygonF& q : it.value()) {
                QPolygonF d;
                for (const QPointF& v : q) d << (m_doc->toDevicePoint(i, v, s, m_rot) + QPointF(pr.topLeft()));
                p.drawPolygon(d);
            }
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QColor(0, 0, 0, 70));
        p.drawRect(pr.adjusted(0, 0, -1, -1));
    }
}

// ------------------------------------------------------------------ selection

void PageView::clearSelectionInternal(bool notify)
{
    const bool had = m_sel.active;
    m_sel = Selection();
    m_selCache.clear();
    m_dragging = false;
    if (notify && had) { viewport()->update(); emit selectionChanged(false); }
}

void PageView::recomputeSelection(int endPage, const QPointF& endPt)
{
    QPointF a = m_anchorPt, b = endPt;
    int pa = m_anchorPage, pb = endPage;
    if (pb < pa || (pb == pa && pointBefore(b, a))) { std::swap(pa, pb); std::swap(a, b); }
    if (m_snap > 0 && pa == pb) m_doc->snapSelection(pa, a, b, m_snap);
    m_sel.active = true;
    m_sel.pa = pa; m_sel.pb = pb; m_sel.a = a; m_sel.b = b;
    m_selCache.clear();
    viewport()->update();
    emit selectionChanged(true);
}

QString PageView::selectedText()
{
    if (!m_doc || !m_sel.active) return QString();
    QStringList parts;
    for (int p = m_sel.pa; p <= m_sel.pb; ++p) {
        QPointF a, b;
        pageSelectionRange(p, a, b);
        QString t = m_doc->selectionText(p, a, b);
        while (t.endsWith('\n') || t.endsWith('\r')) t.chop(1);
        if (!t.isEmpty()) parts << t;
    }
    return parts.join('\n');
}

void PageView::selectAll()
{
    if (!m_doc || pageCount() == 0) return;
    m_sel.active = true;
    m_sel.pa = 0; m_sel.pb = pageCount() - 1;
    m_sel.a = QPointF(-1e5, -1e5); m_sel.b = QPointF(1e5, 1e5);
    m_selCache.clear();
    viewport()->update();
    emit selectionChanged(true);
}

void PageView::deselect() { clearSelectionInternal(true); }

void PageView::copySelection()
{
    if (!m_sel.active) return;
    QApplication::setOverrideCursor(Qt::WaitCursor);   // "select all" on a big file can take a moment
    const QString t = selectedText();
    QApplication::restoreOverrideCursor();
    if (!t.isEmpty()) QApplication::clipboard()->setText(t);
}

void PageView::setCursorForPos(const QPoint& vp)
{
    if (m_tool == Tool::Hand) { viewport()->setCursor(m_panning ? Qt::ClosedHandCursor : Qt::OpenHandCursor); return; }
    int p; QPointF pt;
    viewport()->setCursor(mapToPage(vp, false, p, pt) ? Qt::IBeamCursor : Qt::ArrowCursor);
}

void PageView::mousePressEvent(QMouseEvent* e)
{
    setFocus();
    if (!m_doc) return;
    const bool pan = (e->button() == Qt::MiddleButton) || (e->button() == Qt::LeftButton && m_tool == Tool::Hand);
    if (pan) {
        m_panning = true;
        m_panStart = e->pos();
        m_panH = horizontalScrollBar()->value();
        m_panV = verticalScrollBar()->value();
        viewport()->setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (e->button() != Qt::LeftButton) return;

    const bool triple = m_dblValid && m_lastDblClick.isValid() &&
                        m_lastDblClick.elapsed() < QApplication::doubleClickInterval();
    int p; QPointF pt;
    clearSelectionInternal(true);
    if (!mapToPage(e->pos(), false, p, pt)) return;     // clicked in the grey margin: just deselect
    m_snap = triple ? 2 : 0;
    m_anchorPage = p; m_anchorPt = pt;
    m_dragging = true;
    m_autoTimer.start();
    if (triple) { recomputeSelection(p, pt); m_dblValid = false; }
}

void PageView::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (!m_doc || e->button() != Qt::LeftButton || m_tool != Tool::Select) return;
    int p; QPointF pt;
    if (!mapToPage(e->pos(), false, p, pt)) return;
    m_snap = 1;
    m_anchorPage = p; m_anchorPt = pt;
    m_dragging = true;
    m_autoTimer.start();
    recomputeSelection(p, pt);
    m_lastDblClick.restart();
    m_dblValid = true;
}

void PageView::mouseMoveEvent(QMouseEvent* e)
{
    if (m_panning) {
        horizontalScrollBar()->setValue(m_panH - (e->pos().x() - m_panStart.x()));
        verticalScrollBar()->setValue(m_panV - (e->pos().y() - m_panStart.y()));
        return;
    }
    if (m_dragging && (e->buttons() & Qt::LeftButton)) {
        int p; QPointF pt;
        if (mapToPage(e->pos(), true, p, pt)) recomputeSelection(p, pt);
        return;
    }
    setCursorForPos(e->pos());
}

void PageView::mouseReleaseEvent(QMouseEvent* e)
{
    Q_UNUSED(e);
    m_dragging = false;
    m_panning = false;
    m_autoTimer.stop();
    setCursorForPos(viewport()->mapFromGlobal(QCursor::pos()));
}

void PageView::autoScrollTick()
{
    if (!m_dragging || !m_doc) { m_autoTimer.stop(); return; }
    const QPoint pos = viewport()->mapFromGlobal(QCursor::pos());
    const int vh = viewport()->height();
    int dy = 0;
    if (pos.y() < 0) dy = pos.y() / 2 - 3;
    else if (pos.y() > vh) dy = (pos.y() - vh) / 2 + 3;
    if (dy == 0) return;
    verticalScrollBar()->setValue(verticalScrollBar()->value() + dy);
    int p; QPointF pt;
    if (mapToPage(pos, true, p, pt)) recomputeSelection(p, pt);
}

void PageView::contextMenuEvent(QContextMenuEvent* e)
{
    if (!m_doc) return;
    QMenu menu(this);
    QAction* copy = menu.addAction(tr("Copy"), this, &PageView::copySelection);
    copy->setEnabled(m_sel.active);
    menu.addAction(tr("Select All"), this, &PageView::selectAll);
    menu.addSeparator();
    menu.addAction(tr("Fit Width"), this, &PageView::fitWidth);
    menu.addAction(tr("Fit Page"), this, &PageView::fitPage);
    menu.addAction(tr("Rotate Clockwise"), this, [this] { rotateBy(90); });
    menu.exec(e->globalPos());
}

void PageView::keyPressEvent(QKeyEvent* e)
{
    const bool noHScroll = horizontalScrollBar()->maximum() == 0;
    switch (e->key()) {
    case Qt::Key_Left:  if (noHScroll) { prevPage(); return; } break;
    case Qt::Key_Right: if (noHScroll) { nextPage(); return; } break;
    case Qt::Key_Space:
        verticalScrollBar()->setValue(verticalScrollBar()->value() +
            ((e->modifiers() & Qt::ShiftModifier) ? -1 : 1) * verticalScrollBar()->pageStep());
        return;
    default: break;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

// ------------------------------------------------------------------ search

void PageView::resetSearchState()
{
    m_needle.clear();
    m_hitList.clear();
    m_pageHits.clear();
    m_curHit = -1;
    m_pendingJump = false;
    m_searchNext = 0;
}

void PageView::cancelSearch()
{
    m_searchTimer.stop();
    m_searching = false;
}

void PageView::clearSearch()
{
    cancelSearch();
    resetSearchState();
    viewport()->update();
    emit currentHitChanged(-1, 0);
    emit searchFinished(0);
}

void PageView::startSearch(const QString& text)
{
    cancelSearch();
    resetSearchState();
    const QString needle = text.trimmed();
    if (!m_doc || needle.isEmpty()) {
        viewport()->update();
        emit currentHitChanged(-1, 0);
        emit searchFinished(0);
        return;
    }
    m_needle = needle;
    m_searchStartPage = currentPage();
    m_searching = true;
    m_pendingJump = true;
    m_searchTimer.start(0);
}

void PageView::searchTick()
{
    if (!m_searching || !m_doc) return;
    QElapsedTimer t; t.start();
    const int n = pageCount();
    while (m_searchNext < n && t.elapsed() < 20 && m_hitList.size() < kMaxHits) {
        const int pg = m_searchNext++;
        const QVector<QRectF> rects = m_doc->search(pg, m_needle);
        for (const QRectF& r : rects) {
            if (m_hitList.size() >= kMaxHits) break;
            const int idx = m_hitList.size();
            m_hitList.push_back({pg, r});
            m_pageHits[pg].push_back(idx);
            QString snip = m_doc->lineTextAt(pg, r);
            if (snip.isEmpty()) snip = m_needle;
            emit hitFound(idx, pg, snip);
        }
    }
    const bool finished = (m_searchNext >= n) || (m_hitList.size() >= kMaxHits);

    if (m_pendingJump) {
        int pick = -1;
        for (int i = 0; i < m_hitList.size(); ++i)
            if (m_hitList[i].page >= m_searchStartPage) { pick = i; break; }
        if (pick < 0 && finished && !m_hitList.isEmpty()) pick = 0;     // wrap around
        if (pick >= 0) { m_pendingJump = false; showHit(pick); }
    }
    emit searchProgress(m_searchNext, n, m_hitList.size());
    viewport()->update();

    if (finished) {
        m_searching = false;
        emit searchFinished(m_hitList.size());
        emit currentHitChanged(m_curHit, m_hitList.size());
    } else {
        m_searchTimer.start(0);
    }
}

void PageView::scrollToHit(int page, const QRectF& pdfRect)
{
    if (m_tops.isEmpty()) return;
    const QRectF r = m_doc->toDevice(page, pdfRect, scale(), m_rot);
    verticalScrollBar()->setValue(int(m_tops[page] + r.top()) - viewport()->height() / 3);
    if (m_contentW > viewport()->width()) {
        const int left = kMargin;
        horizontalScrollBar()->setValue(int(r.left()) + left - viewport()->width() / 3);
    }
}

void PageView::showHit(int index)
{
    if (index < 0 || index >= m_hitList.size()) return;
    m_curHit = index;
    scrollToHit(m_hitList[index].page, m_hitList[index].rect);
    viewport()->update();
    emit currentHitChanged(m_curHit, m_hitList.size());
}

void PageView::nextHit()
{
    const int n = m_hitList.size();
    if (n == 0) return;
    if (m_curHit < 0) {
        int pick = 0;
        for (int i = 0; i < n; ++i) if (m_hitList[i].page >= currentPage()) { pick = i; break; }
        showHit(pick);
    } else {
        showHit((m_curHit + 1) % n);
    }
}

void PageView::prevHit()
{
    const int n = m_hitList.size();
    if (n == 0) return;
    showHit(m_curHit < 0 ? n - 1 : (m_curHit - 1 + n) % n);
}
