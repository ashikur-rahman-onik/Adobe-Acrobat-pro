#include "document_tab.h"
#include "page_view.h"
#include "thumbnail_list.h"
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

DocumentTab::DocumentTab(QWidget* parent) : QWidget(parent)
{
    m_view = new PageView;

    // ---- side panel
    m_side = new QTabWidget;
    m_side->setDocumentMode(true);
    m_thumbs = new ThumbnailList;
    m_outline = new QTreeWidget;
    m_outline->setHeaderHidden(true);
    m_outline->setFrameShape(QFrame::NoFrame);
    m_resultsPage = new QWidget;
    {
        auto* l = new QVBoxLayout(m_resultsPage);
        l->setContentsMargins(0, 4, 0, 0);
        l->setSpacing(2);
        m_resultsInfo = new QLabel(tr("Press Ctrl+F to search"));
        m_resultsInfo->setContentsMargins(6, 0, 6, 0);
        m_results = new QListWidget;
        m_results->setFrameShape(QFrame::NoFrame);
        m_results->setWordWrap(true);
        l->addWidget(m_resultsInfo);
        l->addWidget(m_results, 1);
    }
    m_side->addTab(m_thumbs, tr("Pages"));
    m_side->addTab(m_outline, tr("Bookmarks"));
    m_side->addTab(m_resultsPage, tr("Results"));
    m_side->setMinimumWidth(170);

    // ---- find bar
    m_findBar = new QWidget;
    {
        auto* l = new QHBoxLayout(m_findBar);
        l->setContentsMargins(6, 3, 6, 3);
        l->addWidget(new QLabel(tr("Find:")));
        m_findEdit = new QLineEdit;
        m_findEdit->setClearButtonEnabled(true);
        m_findEdit->setMinimumWidth(240);
        m_findEdit->installEventFilter(this);
        l->addWidget(m_findEdit);
        auto* prev = new QToolButton; prev->setText(QStringLiteral("\u25B2")); prev->setToolTip(tr("Previous match (Shift+Enter)"));
        auto* next = new QToolButton; next->setText(QStringLiteral("\u25BC")); next->setToolTip(tr("Next match (Enter)"));
        auto* close = new QToolButton; close->setText(QStringLiteral("\u2715")); close->setToolTip(tr("Close (Esc)"));
        l->addWidget(prev);
        l->addWidget(next);
        m_findStatus = new QLabel;
        l->addWidget(m_findStatus);
        l->addStretch(1);
        l->addWidget(close);
        connect(prev, &QToolButton::clicked, this, &DocumentTab::findPrev);
        connect(next, &QToolButton::clicked, this, &DocumentTab::findNext);
        connect(close, &QToolButton::clicked, this, &DocumentTab::hideFindBar);
    }
    m_findBar->hide();
    m_findTimer = new QTimer(this);
    m_findTimer->setSingleShot(true);
    m_findTimer->setInterval(350);
    connect(m_findTimer, &QTimer::timeout, this, &DocumentTab::runSearch);
    connect(m_findEdit, &QLineEdit::textChanged, this, [this] { m_findTimer->start(); });

    // ---- layout
    auto* center = new QWidget;
    auto* cl = new QVBoxLayout(center);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);
    cl->addWidget(m_findBar);
    cl->addWidget(m_view, 1);

    m_split = new QSplitter(Qt::Horizontal);
    m_split->addWidget(m_side);
    m_split->addWidget(center);
    m_split->setChildrenCollapsible(false);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    m_split->setSizes({200, 1000});
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(m_split);

    // ---- wiring
    connect(m_view, &PageView::pageChanged, this, [this](int p, int) {
        m_thumbs->setCurrentPage(p);
        emit statusChanged();
    });
    connect(m_view, &PageView::zoomChanged, this, [this] { emit statusChanged(); });
    connect(m_view, &PageView::selectionChanged, this, [this] { emit statusChanged(); });
    connect(m_thumbs, &ThumbnailList::pageActivated, m_view, &PageView::goToPage);
    connect(m_outline, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it) {
        const int page = it->data(0, Qt::UserRole).toInt();
        if (it->data(0, Qt::UserRole).isValid() && page >= 0) m_view->goToPage(page);
    });
    connect(m_results, &QListWidget::itemClicked, this, [this](QListWidgetItem* it) {
        m_view->showHit(m_results->row(it));
    });
    connect(m_view, &PageView::hitFound, this, [this](int, int page, const QString& snippet) {
        m_results->addItem(tr("Page %1 \u2014 %2").arg(page + 1).arg(snippet));
    });
    connect(m_view, &PageView::searchProgress, this, [this](int, int, int) { updateFindStatus(); });
    connect(m_view, &PageView::searchFinished, this, [this](int) { updateFindStatus(); });
    connect(m_view, &PageView::currentHitChanged, this, [this](int idx, int) {
        if (idx >= 0 && idx < m_results->count()) {
            QSignalBlocker b(m_results);
            m_results->setCurrentRow(idx);
        }
        updateFindStatus();
    });
}

bool DocumentTab::openFile(const QString& path)
{
    if (!m_view->openFile(path)) return false;
    m_thumbs->setDocument(m_view->document());
    m_thumbs->setCurrentPage(0);
    buildOutline();
    return true;
}

QString DocumentTab::filePath() const { return m_view->filePath(); }

bool DocumentTab::sidePanelVisible() const { return m_side->isVisible(); }
void DocumentTab::setSidePanelVisible(bool v) { m_side->setVisible(v); }

void DocumentTab::buildOutline()
{
    m_outline->clear();
    const QVector<OutlineItem> items = m_view->document()->outline();
    if (items.isEmpty()) {
        auto* it = new QTreeWidgetItem(m_outline);
        it->setText(0, tr("No bookmarks in this document"));
        it->setFlags(Qt::NoItemFlags);
        return;
    }
    QVector<QTreeWidgetItem*> stack;
    for (const OutlineItem& o : items) {
        while (stack.size() > o.depth) stack.pop_back();
        QTreeWidgetItem* it = stack.isEmpty() ? new QTreeWidgetItem(m_outline)
                                              : new QTreeWidgetItem(stack.last());
        it->setText(0, o.title);
        it->setData(0, Qt::UserRole, o.page);
        stack.push_back(it);
    }
    m_outline->expandToDepth(0);
}

// ------------------------------------------------------------------ find

void DocumentTab::showFindBar()
{
    m_findBar->show();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void DocumentTab::hideFindBar()
{
    m_findTimer->stop();
    m_findBar->hide();
    m_lastSearched.clear();
    m_results->clear();
    m_resultsInfo->setText(tr("Press Ctrl+F to search"));
    m_view->clearSearch();
    m_findStatus->clear();
    m_view->setFocus();
}

void DocumentTab::runSearch()
{
    const QString text = m_findEdit->text().trimmed();
    m_results->clear();
    m_lastSearched = text;
    m_view->startSearch(text);
    if (!text.isEmpty()) {
        m_side->setCurrentWidget(m_resultsPage);
        setSidePanelVisible(true);
    }
    updateFindStatus();
}

void DocumentTab::findNext()
{
    if (!m_findBar->isVisible()) { showFindBar(); return; }
    m_findTimer->stop();
    if (m_findEdit->text().trimmed() != m_lastSearched) { runSearch(); return; }
    m_view->nextHit();
}

void DocumentTab::findPrev()
{
    if (!m_findBar->isVisible()) { showFindBar(); return; }
    m_findTimer->stop();
    if (m_findEdit->text().trimmed() != m_lastSearched) { runSearch(); return; }
    m_view->prevHit();
}

void DocumentTab::updateFindStatus()
{
    const int hits = m_view->hitCount();
    QString t, info;
    if (m_lastSearched.isEmpty()) {
        info = tr("Press Ctrl+F to search");
    } else if (m_view->isSearching()) {
        t = tr("Searching\u2026 %1 found").arg(hits);
        info = t;
    } else if (hits == 0) {
        t = tr("No matches");
        info = t;
    } else {
        const int cur = m_view->currentHit();
        t = cur >= 0 ? tr("%1 of %2").arg(cur + 1).arg(hits) : tr("%1 matches").arg(hits);
        info = tr("%1 matches for \u201C%2\u201D").arg(hits).arg(m_lastSearched);
        if (hits >= 3000) info += tr(" (showing first 3000)");
    }
    m_findStatus->setText(t);
    m_resultsInfo->setText(info);
}

bool DocumentTab::eventFilter(QObject* obj, QEvent* ev)
{
    if (obj == m_findEdit && ev->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(ev);
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            if (k->modifiers() & Qt::ShiftModifier) findPrev(); else findNext();
            return true;
        }
        if (k->key() == Qt::Key_Escape) { hideFindBar(); return true; }
    }
    return QWidget::eventFilter(obj, ev);
}
