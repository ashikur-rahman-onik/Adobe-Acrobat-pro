#include "main_window.h"
#include "page_view.h"
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyleFactory>
#include <QTabWidget>
#include <QToolBar>

static std::unique_ptr<QSettings> makeSettings()
{
    // Portable mode: a file named portable.flag next to the EXE keeps settings in settings.ini there.
    const QString dir = QCoreApplication::applicationDirPath();
    if (QFile::exists(dir + "/portable.flag"))
        return std::make_unique<QSettings>(dir + "/settings.ini", QSettings::IniFormat);
    return std::make_unique<QSettings>(QSettings::NativeFormat, QSettings::UserScope,
                                       "AcrobatX", "PDFStudio");
}

MainWindow::MainWindow() : m_settings(makeSettings())
{
    setWindowTitle("AcrobatX PDF Studio");
    setAcceptDrops(true);
    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    setCentralWidget(m_tabs);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::updateStatus);

    m_pageLabel = new QLabel(tr("No document"));
    m_zoomLabel = new QLabel("100%");
    statusBar()->addWidget(m_pageLabel, 1);
    statusBar()->addPermanentWidget(m_zoomLabel);

    buildMenus();
    buildToolbar();
    applyTheme(m_settings->value("theme", "light").toString());

    restoreGeometry(m_settings->value("geometry").toByteArray());
    if (!m_settings->contains("geometry")) resize(1200, 800);
    m_lastDir = m_settings->value("lastDir").toString();
    updateStatus();
}

PageView* MainWindow::current() const { return qobject_cast<PageView*>(m_tabs->currentWidget()); }

void MainWindow::buildMenus()
{
    auto* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&Open..."), this, &MainWindow::openDialog, QKeySequence::Open);
    m_recentMenu = file->addMenu(tr("Open &Recent"));
    file->addAction(tr("Save a &Copy As..."), this, &MainWindow::saveCopy, QKeySequence::SaveAs);
    file->addAction(tr("&Print..."), this, &MainWindow::printDoc, QKeySequence::Print);
    file->addSeparator();
    file->addAction(tr("&Close Tab"), this, [this] { closeTab(m_tabs->currentIndex()); }, QKeySequence::Close);
    file->addAction(tr("E&xit"), this, &QWidget::close, QKeySequence("Ctrl+Q"));
    rebuildRecentMenu();

    auto* edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(tr("&Find"), this, [this] { m_search->setFocus(); m_search->selectAll(); }, QKeySequence::Find);
    edit->addAction(tr("Find &Next"), this, [this] { if (auto* v = current()) v->find(m_search->text(), true); }, QKeySequence::FindNext);
    edit->addAction(tr("Find &Previous"), this, [this] { if (auto* v = current()) v->find(m_search->text(), false); }, QKeySequence::FindPrevious);

    auto* view = menuBar()->addMenu(tr("&View"));
    view->addAction(tr("Zoom &In"), this, [this] { if (auto* v = current()) v->zoomIn(); }, QKeySequence("Ctrl+="));
    view->addAction(tr("Zoom &Out"), this, [this] { if (auto* v = current()) v->zoomOut(); }, QKeySequence("Ctrl+-"));
    view->addAction(tr("Fit &Width"), this, [this] { if (auto* v = current()) v->fitWidth(); }, QKeySequence("Ctrl+1"));
    view->addAction(tr("Fit &Page"), this, [this] { if (auto* v = current()) v->fitPage(); }, QKeySequence("Ctrl+0"));
    view->addAction(tr("Rotate &Clockwise"), this, [this] { if (auto* v = current()) v->rotateBy(90); }, QKeySequence("Ctrl+Shift+="));
    view->addAction(tr("Rotate Counter&clockwise"), this, [this] { if (auto* v = current()) v->rotateBy(-90); }, QKeySequence("Ctrl+Shift+-"));
    view->addAction(tr("&Full Screen"), this, &MainWindow::toggleFullscreen, QKeySequence(Qt::Key_F11));
    view->addSeparator();
    auto* themeMenu = view->addMenu(tr("&Theme"));
    auto* group = new QActionGroup(this);
    for (const char* name : {"light", "dark"}) {
        QAction* a = themeMenu->addAction(tr(name));
        a->setCheckable(true);
        a->setChecked(m_settings->value("theme", "light").toString() == name);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, name] { setTheme(name); });
    }

    auto* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About"), this, &MainWindow::about);
}

void MainWindow::buildToolbar()
{
    auto* tb = addToolBar(tr("Main"));
    tb->setObjectName("mainToolbar");
    tb->setMovable(false);
    tb->addAction(tr("Open"), this, &MainWindow::openDialog);
    tb->addAction(tr("Print"), this, &MainWindow::printDoc);
    tb->addSeparator();
    tb->addAction(tr("\u25C0 Prev"), this, [this] { if (auto* v = current()) v->prevPage(); });
    m_pageSpin = new QSpinBox;
    m_pageSpin->setRange(1, 1);
    m_pageSpin->setKeyboardTracking(false);
    tb->addWidget(m_pageSpin);
    connect(m_pageSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int p) {
        if (auto* v = current()) if (v->currentPage() != p - 1) v->goToPage(p - 1);
    });
    tb->addAction(tr("Next \u25B6"), this, [this] { if (auto* v = current()) v->nextPage(); });
    tb->addSeparator();
    tb->addAction(tr("\u2212"), this, [this] { if (auto* v = current()) v->zoomOut(); });
    tb->addAction(tr("+"), this, [this] { if (auto* v = current()) v->zoomIn(); });
    tb->addAction(tr("Fit Width"), this, [this] { if (auto* v = current()) v->fitWidth(); });
    tb->addAction(tr("Fit Page"), this, [this] { if (auto* v = current()) v->fitPage(); });
    tb->addAction(tr("Rotate"), this, [this] { if (auto* v = current()) v->rotateBy(90); });
    tb->addSeparator();
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search in document..."));
    m_search->setMaximumWidth(260);
    m_search->setClearButtonEnabled(true);
    tb->addWidget(m_search);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (auto* v = current()) {
            if (!v->find(m_search->text(), true))
                statusBar()->showMessage(tr("No matches found"), 3000);
        }
    });
}

void MainWindow::openFiles(const QStringList& paths)
{
    for (const QString& path : paths) {
        // already open? just switch to it
        bool found = false;
        for (int i = 0; i < m_tabs->count(); ++i) {
            auto* v = qobject_cast<PageView*>(m_tabs->widget(i));
            if (v && QFileInfo(v->filePath()) == QFileInfo(path)) { m_tabs->setCurrentIndex(i); found = true; break; }
        }
        if (found) continue;

        auto* view = new PageView;
        view->setCacheBudgetMB(m_settings->value("cacheMB", 160).toInt());
        if (!view->openFile(path)) { delete view; continue; }
        connect(view, &PageView::pageChanged, this, &MainWindow::updateStatus);
        connect(view, &PageView::zoomChanged, this, &MainWindow::updateStatus);
        const int idx = m_tabs->addTab(view, QFileInfo(path).fileName());
        m_tabs->setTabToolTip(idx, path);
        m_tabs->setCurrentIndex(idx);
        addRecent(path);
    }
}

void MainWindow::openDialog()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open PDF"), m_lastDir, tr("PDF files (*.pdf)"));
    if (files.isEmpty()) return;
    m_lastDir = QFileInfo(files.first()).absolutePath();
    openFiles(files);
}

void MainWindow::saveCopy()
{
    auto* v = current();
    if (!v) return;
    const QString dst = QFileDialog::getSaveFileName(this, tr("Save a Copy"),
                          QFileInfo(v->filePath()).fileName(), tr("PDF files (*.pdf)"));
    if (dst.isEmpty()) return;
    if (QFile::exists(dst)) QFile::remove(dst);
    if (!QFile::copy(v->filePath(), dst))
        QMessageBox::warning(this, tr("Save failed"), tr("Could not write:\n%1").arg(dst));
}

void MainWindow::printDoc()
{
    auto* v = current();
    if (!v) return;
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dlg(&printer, this);
    dlg.setMinMax(1, v->pageCount());
    if (dlg.exec() != QDialog::Accepted) return;
    int from = 1, to = v->pageCount();
    if (printer.printRange() == QPrinter::PageRange) { from = printer.fromPage(); to = printer.toPage(); }

    QPainter painter(&printer);
    QApplication::setOverrideCursor(Qt::WaitCursor);
    for (int p = from - 1; p < to; ++p) {
        if (p > from - 1) printer.newPage();
        const QImage img = v->document()->render(p, 200.0 / 72.0, 0);   // 200 dpi raster
        if (img.isNull()) continue;
        QSize target = img.size();
        target.scale(painter.viewport().size(), Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint(0, 0), target), img);
    }
    painter.end();
    QApplication::restoreOverrideCursor();
}

void MainWindow::closeTab(int index)
{
    if (index < 0) return;
    QWidget* w = m_tabs->widget(index);
    m_tabs->removeTab(index);
    delete w;   // frees the MuPDF document and the page cache
    updateStatus();
}

void MainWindow::updateStatus()
{
    auto* v = current();
    const bool has = v != nullptr;
    if (!has) { m_pageLabel->setText(tr("No document")); setWindowTitle("AcrobatX PDF Studio"); return; }
    const int p = v->currentPage() + 1, n = v->pageCount();
    m_pageLabel->setText(tr("Page %1 / %2").arg(p).arg(n));
    m_zoomLabel->setText(QString("%1%").arg(qRound(v->zoom() * 100)));
    m_pageSpin->blockSignals(true);
    m_pageSpin->setRange(1, n);
    m_pageSpin->setValue(p);
    m_pageSpin->blockSignals(false);
    setWindowTitle(QFileInfo(v->filePath()).fileName() + " - AcrobatX PDF Studio");
}

void MainWindow::addRecent(const QString& path)
{
    QStringList r = m_settings->value("recent").toStringList();
    r.removeAll(path); r.prepend(path);
    while (r.size() > 10) r.removeLast();
    m_settings->setValue("recent", r);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    m_recentMenu->clear();
    const QStringList r = m_settings->value("recent").toStringList();
    for (const QString& p : r)
        m_recentMenu->addAction(QFileInfo(p).fileName(), this, [this, p] { openFiles({p}); });
    m_recentMenu->addSeparator();
    m_recentMenu->addAction(tr("Clear Recent"), this, [this] { m_settings->remove("recent"); rebuildRecentMenu(); });
}

void MainWindow::setTheme(const QString& name) { m_settings->setValue("theme", name); applyTheme(name); }

void MainWindow::applyTheme(const QString& name)
{
    qApp->setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    if (name == "dark") {
        p.setColor(QPalette::Window, QColor(45, 47, 52));
        p.setColor(QPalette::WindowText, QColor(230, 230, 230));
        p.setColor(QPalette::Base, QColor(32, 33, 37));
        p.setColor(QPalette::AlternateBase, QColor(45, 47, 52));
        p.setColor(QPalette::Text, QColor(230, 230, 230));
        p.setColor(QPalette::Button, QColor(55, 58, 64));
        p.setColor(QPalette::ButtonText, QColor(230, 230, 230));
        p.setColor(QPalette::Dark, QColor(24, 25, 28));        // PDF canvas background
        p.setColor(QPalette::Highlight, QColor(178, 24, 43));
        p.setColor(QPalette::HighlightedText, Qt::white);
    } else {
        p = qApp->style()->standardPalette();
        p.setColor(QPalette::Dark, QColor(120, 124, 130));
        p.setColor(QPalette::Highlight, QColor(178, 24, 43));
        p.setColor(QPalette::HighlightedText, Qt::white);
    }
    qApp->setPalette(p);
}

void MainWindow::toggleFullscreen() { isFullScreen() ? showNormal() : showFullScreen(); }

void MainWindow::about()
{
    QMessageBox::about(this, tr("About"),
        tr("<b>AcrobatX PDF Studio</b> %1<br>Free PDF reader built with Qt 5 and MuPDF.<br>"
           "Licensed under AGPL-3.0. See THIRD_PARTY_NOTICES.md.").arg(APP_VERSION_STR));
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    m_settings->setValue("geometry", saveGeometry());
    m_settings->setValue("lastDir", m_lastDir);
    e->accept();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e)
{
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent* e)
{
    QStringList files;
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile() && u.toLocalFile().endsWith(".pdf", Qt::CaseInsensitive)) files << u.toLocalFile();
    if (!files.isEmpty()) openFiles(files);
}
