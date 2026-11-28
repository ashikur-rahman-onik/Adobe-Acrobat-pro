#include "thumbnail_list.h"
#include <QPainter>
#include <QStyledItemDelegate>

namespace {
class ThumbDelegate : public QStyledItemDelegate {
public:
    explicit ThumbDelegate(ThumbnailList* list) : QStyledItemDelegate(list), m_list(list) {}

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& idx) const override
    {
        return QSize(ThumbnailList::kThumbW + 16, m_list->thumbSizeFor(idx.row()).height() + 32);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override
    {
        const int page = idx.row();
        const QRect r = opt.rect;
        const bool sel = opt.state & QStyle::State_Selected;
        if (sel) {
            QColor c = opt.palette.color(QPalette::Highlight);
            c.setAlpha(70);
            p->fillRect(r.adjusted(2, 2, -2, -2), c);
        }
        const QSize ts = m_list->thumbSizeFor(page);
        const QRect tr(r.left() + (r.width() - ts.width()) / 2, r.top() + 6, ts.width(), ts.height());
        const QPixmap pm = m_list->pixmapFor(page);
        if (pm.isNull()) p->fillRect(tr, Qt::white);
        else p->drawPixmap(tr, pm);
        p->setPen(sel ? opt.palette.color(QPalette::Highlight) : QColor(0, 0, 0, 90));
        p->drawRect(tr.adjusted(0, 0, -1, -1));
        p->setPen(opt.palette.color(QPalette::Text));
        p->drawText(QRect(r.left(), tr.bottom() + 4, r.width(), 18),
                    Qt::AlignHCenter | Qt::AlignTop, QString::number(page + 1));
    }

private:
    ThumbnailList* m_list;
};
}

ThumbnailList::ThumbnailList(QWidget* parent) : QListWidget(parent)
{
    setItemDelegate(new ThumbDelegate(this));
    setUniformItemSizes(false);
    setSpacing(2);
    setFlow(QListView::TopToBottom);
    setWrapping(false);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setFrameShape(QFrame::NoFrame);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] { renderNext(); });
    connect(this, &QListWidget::clicked, this, [this](const QModelIndex& i) { emit pageActivated(i.row()); });
}

void ThumbnailList::setDocument(PdfDocument* doc)
{
    clear();
    m_pix.clear();
    m_lru.clear();
    m_doc = doc;
    if (doc)
        for (int i = 0; i < doc->pageCount(); ++i) addItem(new QListWidgetItem);
    schedule();
}

QSize ThumbnailList::thumbSizeFor(int page) const
{
    if (!m_doc) return QSize(kThumbW, 160);
    const QSizeF sz = m_doc->deviceSize(page, 1.0, 0);
    const int h = qBound(40, qRound(sz.height() * kThumbW / sz.width()), 360);
    return QSize(kThumbW, h);
}

QPixmap ThumbnailList::pixmapFor(int page) const { return m_pix.value(page); }

void ThumbnailList::setCurrentPage(int page)
{
    if (page < 0 || page >= count() || currentRow() == page) return;
    QSignalBlocker b(this);
    setCurrentRow(page);
    scrollTo(model()->index(page, 0), QAbstractItemView::EnsureVisible);
    schedule();
}

void ThumbnailList::schedule() { if (!m_timer.isActive()) m_timer.start(15); }
void ThumbnailList::scrollContentsBy(int dx, int dy) { QListWidget::scrollContentsBy(dx, dy); schedule(); }
void ThumbnailList::resizeEvent(QResizeEvent* e) { QListWidget::resizeEvent(e); schedule(); }
void ThumbnailList::showEvent(QShowEvent* e) { QListWidget::showEvent(e); schedule(); }

void ThumbnailList::renderNext()
{
    if (!m_doc || count() == 0 || !isVisible()) return;
    int start = 0;
    for (int y : {4, 14, 24, 40}) {
        const QModelIndex i = indexAt(QPoint(viewport()->width() / 2, y));
        if (i.isValid()) { start = i.row(); break; }
    }
    const int vh = viewport()->height();
    for (int row = start; row < count(); ++row) {
        const QRect vr = visualRect(model()->index(row, 0));
        if (vr.top() > vh) break;
        if (vr.bottom() < 0) continue;
        if (m_pix.contains(row)) continue;

        const QSizeF sz = m_doc->deviceSize(row, 1.0, 0);
        const QImage img = m_doc->render(row, double(kThumbW) / sz.width(), 0);
        m_pix.insert(row, QPixmap::fromImage(img));
        m_lru.prepend(row);
        while (m_lru.size() > 250) m_pix.remove(m_lru.takeLast());
        viewport()->update();
        m_timer.start(10);      // next one on the following tick, keeps the UI responsive
        return;
    }
}
