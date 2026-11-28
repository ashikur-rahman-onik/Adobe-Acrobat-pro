#pragma once
#include <QAbstractScrollArea>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPoint>
#include <QPolygonF>
#include <QTimer>
#include <QVector>
#include <memory>
#include "pdf_document.h"

// Continuous-scroll PDF view with lazy rendering, byte-budgeted page cache,
// text selection / copy, hand tool and asynchronous (non-blocking) search.
class PageView : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum class FitMode { None, Width, Page };
    enum class Tool { Select, Hand };
    explicit PageView(QWidget* parent = nullptr);

    bool openFile(const QString& path);          // asks for password if needed
    QString filePath() const { return m_path; }
    int pageCount() const { return m_doc ? m_doc->pageCount() : 0; }
    int currentPage() const;                     // 0-based
    double zoom() const { return m_zoom; }       // 1.0 = 100% (96 dpi)
    PdfDocument* document() { return m_doc.get(); }
    Tool tool() const { return m_tool; }

    bool hasSelection() const { return m_sel.active; }
    QString selectedText();

    int hitCount() const { return m_hitList.size(); }
    int currentHit() const { return m_curHit; }
    bool isSearching() const { return m_searching; }

public slots:
    void setZoom(double z);
    void zoomIn();
    void zoomOut();
    void fitWidth();
    void fitPage();
    void rotateBy(int degrees);
    void goToPage(int page);
    void nextPage();
    void prevPage();
    void setCacheBudgetMB(int mb);
    void setTool(PageView::Tool t);

    void selectAll();
    void deselect();
    void copySelection();

    void startSearch(const QString& text);       // async; emits hitFound/searchProgress/searchFinished
    void cancelSearch();
    void clearSearch();
    void nextHit();
    void prevHit();
    void showHit(int index);

signals:
    void pageChanged(int page, int count);
    void zoomChanged(double zoom);
    void selectionChanged(bool hasSelection);
    void hitFound(int index, int page, const QString& snippet);
    void searchProgress(int pagesDone, int pagesTotal, int hits);
    void searchFinished(int hits);
    void currentHitChanged(int index, int total);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    struct Selection { bool active = false; int pa = -1, pb = -1; QPointF a, b; };
    struct Hit { int page; QRectF rect; };

    static constexpr int kMargin = 14;
    static constexpr int kMaxHits = 3000;
    static constexpr double kMinZoom = 0.25, kMaxZoom = 64.0;
    double scale() const { return m_zoom * 96.0 / 72.0; }

    void relayout();
    int pageAtY(int y) const;
    QRect pageRect(int page) const;              // in viewport coordinates
    bool mapToPage(const QPoint& vp, bool clamp, int& page, QPointF& pdfPt) const;
    QImage cachedPage(int page, double s);
    void scrollToHit(int page, const QRectF& pdfRect);
    void setCursorForPos(const QPoint& vp);

    void recomputeSelection(int endPage, const QPointF& endPt);
    void clearSelectionInternal(bool notify);
    void pageSelectionRange(int page, QPointF& a, QPointF& b) const;
    void autoScrollTick();

    void searchTick();
    void resetSearchState();

    std::unique_ptr<PdfDocument> m_doc;
    QString m_path;
    double m_zoom = 1.0;
    FitMode m_fit = FitMode::Width;
    Tool m_tool = Tool::Select;
    int m_rot = 0;
    QVector<int> m_tops, m_w, m_h;
    int m_contentW = 0, m_totalH = 0;
    int m_lastEmittedPage = -1;

    QHash<QString, QImage> m_cache;
    QList<QString> m_lru;
    qint64 m_cacheBytes = 0, m_budget = 160ll << 20;

    // selection / mouse
    Selection m_sel;
    QHash<int, QVector<QPolygonF>> m_selCache;
    bool m_dragging = false, m_panning = false;
    int m_anchorPage = -1;
    QPointF m_anchorPt;
    int m_snap = 0;                              // 0 chars, 1 words, 2 lines
    QElapsedTimer m_lastDblClick;
    bool m_dblValid = false;
    QPoint m_panStart; int m_panH = 0, m_panV = 0;
    QTimer m_autoTimer;

    // search
    QString m_needle;
    QVector<Hit> m_hitList;
    QHash<int, QVector<int>> m_pageHits;         // page -> indices into m_hitList
    int m_curHit = -1;
    bool m_searching = false, m_pendingJump = false;
    int m_searchNext = 0, m_searchStartPage = 0;
    QTimer m_searchTimer;
};
Q_DECLARE_METATYPE(PageView::Tool)
