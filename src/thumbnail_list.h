#pragma once
#include <QHash>
#include <QList>
#include <QListWidget>
#include <QPixmap>
#include <QTimer>
#include "pdf_document.h"

// Page thumbnails ("slide sorter" style list). Thumbnails are rendered lazily, one per timer
// tick, only for rows that are visible, and kept in a small LRU cache.
class ThumbnailList : public QListWidget {
    Q_OBJECT
public:
    static constexpr int kThumbW = 120;
    explicit ThumbnailList(QWidget* parent = nullptr);
    void setDocument(PdfDocument* doc);
    void setCurrentPage(int page);
    QPixmap pixmapFor(int page) const;      // null if not rendered yet
    QSize thumbSizeFor(int page) const;     // size of the thumbnail image only

signals:
    void pageActivated(int page);

protected:
    void scrollContentsBy(int dx, int dy) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    void renderNext();
    void schedule();

    PdfDocument* m_doc = nullptr;
    QHash<int, QPixmap> m_pix;
    QList<int> m_lru;
    QTimer m_timer;
};
