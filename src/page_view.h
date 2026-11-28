#pragma once
#include <QAbstractScrollArea>
#include <QHash>
#include <QImage>
#include <QList>
#include <QVector>
#include <memory>
#include "pdf_document.h"

// Continuous-scroll PDF view. Only visible pages are rendered; rendered pages live in a
// byte-budgeted LRU cache. Very large zoom levels render only the visible clip.
class PageView : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum class FitMode { None, Width, Page };
    explicit PageView(QWidget* parent = nullptr);

    bool openFile(const QString& path);          // asks for password if needed
    QString filePath() const { return m_path; }
    int pageCount() const { return m_doc ? m_doc->pageCount() : 0; }
    int currentPage() const;                     // 0-based
    double zoom() const { return m_zoom; }       // 1.0 = 100% (96 dpi)
    PdfDocument* document() { return m_doc.get(); }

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
    bool find(const QString& text, bool forward);
    void setCacheBudgetMB(int mb);

signals:
    void pageChanged(int page, int count);
    void zoomChanged(double zoom);

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    static constexpr int kMargin = 14;
    static constexpr double kMinZoom = 0.25, kMaxZoom = 64.0;
    double scale() const { return m_zoom * 96.0 / 72.0; }
    void relayout();
    int pageAtY(int y) const;
    QImage cachedPage(int page, double s);
    QVector<QRectF> hitsFor(int page);
    void scrollToHit(int page, const QRectF& pdfRect);

    std::unique_ptr<PdfDocument> m_doc;
    QString m_path;
    double m_zoom = 1.0;
    FitMode m_fit = FitMode::Width;
    int m_rot = 0;
    QVector<int> m_tops, m_w, m_h;
    int m_contentW = 0, m_totalH = 0;

    QHash<QString, QImage> m_cache;
    QList<QString> m_lru;
    qint64 m_cacheBytes = 0, m_budget = 160ll << 20;

    QString m_needle;
    QHash<int, QVector<QRectF>> m_hits;
    int m_hitPage = -1, m_hitIdx = -1;
    int m_lastEmittedPage = -1;
};
