#include "main_window.h"
#include "document_tab.h"
#include "page_view.h"
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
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
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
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

    m_tabs = new QTabWidget;
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setDocumentMode(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);
    connect(m_tabs, &QTabWidget::currentChanged, this, &MainWindow::updateStatus);

    m_welcome = new QLabel(tr("<h2>AcrobatX PDF Studio</h2><p>Open a PDF with <b>Ctrl+O</b> or drop files here.</p>"));
    m_welcome->setAlignment(Qt::AlignCenter);
    m_stack = new QStackedWidget;
    m_stack->addWidget(m_welcome);
    m_stack->addWidget(m_tabs);
    setCentralWidget(m_stack);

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

DocumentTab* MainWindow::current() const { return qobject_cast<DocumentTab*>(m_tabs->currentWidget()); }
PageView* MainWindow::view() const { auto* t = current(); return t ? t->view() : nullptr; }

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
    edit->addAction(tr("&Copy"), this, [this] { if (auto* v = view()) v->copySelection(); }, QKeySequence::Copy);
    edit->addAction(tr("Select &All"), this, [this] { if (auto* v = view()) v->selectAll(); }, QKeySequence::SelectAll);
    edit->addAction(tr("&Deselect"), this, [this] { if (auto* v = view()) v->deselect(); }, QKeySequence("Ctrl+Shift+A"));
    edit->addSeparator();
    edit->addAction(tr("&Find..."), this, [this] { if (auto* t = current()) t->showFindBar(); }, QKeySequence::Find);
    edit->addAction(tr("Find &Next"), this, [this] { if (auto* t = current()) t->findNext(); }, QKeySequence::FindNext);
    edit->addAction(tr("Find &Previous"), this, [this] { if (auto* t = current()) t->findPrev(); }, QKeySequence::FindPrevious);

    auto* viewMenu = menuBar()->addMenu(tr("&View"));
    viewMenu->addAction(tr("Zoom &In"), this, [this] { if (auto* v = view()) v->zoomIn(); }, QKeySequence("Ctrl+="));
    viewMenu->addAction(tr("Zoom &Out"), this, [this] { if (auto* v = view()) v->zoomOut(); }, QKeySequence("Ctrl+-"));
    viewMenu->addAction(tr("Fit &Width"), this, [this] { if (auto* v = view()) v->fitWidth(); }, QKeySequence("Ctrl+1"));
    viewMenu->addAction(tr("Fit &Page"), this, [this] { if (auto* v = view()) v->fitPage(); }, QKeySequence("Ctrl+0"));
    viewMenu->addAction(tr("Rotate &Clockwise"), this, [this] { if (auto* v = view()) v->rotateBy(90); }, QKeySequence("Ctrl+Shift+="));
    viewMenu->addAction(tr("Rotate Counter&clockwise"), this, [this] { if (auto* v = view()) v->rotateBy(-90); }, QKeySequence("Ctrl+Shift+-"));
    viewMenu->addSeparator();
    m_actSide = viewMenu->addAction(tr("Show &Side Panel"));
    m_actSide->setCheckable(true);
    m_actSide->setChecked(true);
    m_actSide->setShortcut(QKeySequence(Qt::Key_F4));
    connect(m_actSide, &QAction::toggled, this, [this](bool on) {
        m_settings->setValue("sidePanel", on);
        for (int i = 0; i < m_tabs->count(); ++i)
            if (auto* t = qobject_cast<DocumentTab*>(m_tabs->widget(i))) t->setSidePanelVisible(on);
    });
    viewMenu->addAction(tr("&Full Screen"), this, &MainWindow::toggleFullscreen, QKeySequence(Qt::Key_F11));
    viewMenu->addSeparator();
    auto* themeMenu = viewMenu->addMenu(tr("&Theme"));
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
    tb->addAction(m_actSide);
    m_actSide->setText(tr("Pages"));
    tb->addSeparator();

    tb->addAction(tr("\u25C0 Prev"), this, [this] { if (auto* v = view()) v->prevPage(); });
    m_pageSpin = new QSpinBox;
    m_pageSpin->setRange(1, 1);
    m_pageSpin->setKeyboardTracking(false);
    tb->addWidget(m_pageSpin);
    m_pageCount = new QLabel(" / 0 ");
    tb->addWidget(m_pageCount);
    connect(m_pageSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int p) {
        if (auto* v = view()) if (v->currentPage() != p - 1) v->goToPage(p - 1);
    });
    tb->addAction(tr("Next \u25B6"), this, [this] { if (auto* v = view()) v->nextPage(); });
    tb->addSeparator();

    tb->addAction(tr("\u2212"), this, [this] { if (auto* v = view()) v->zoomOut(); });
    m_zoomCombo = new QComboBox;
    m_zoomCombo->setEditable(true);
    m_zoomCombo->setInsertPolicy(QComboBox::NoInsert);
    m_zoomCombo->setFixedWidth(88);
    for (int z : {25, 50, 75, 100, 125, 150, 200, 300, 400, 800, 1600, 3200, 6400})
        m_zoomCombo->addItem(QString("%1%").arg(z));
    tb->addWidget(m_zoomCombo);
    tb->addAction(tr("+"), this, [this] { if (auto* v = view()) v->zoomIn(); });
    connect(m_zoomCombo, QOverload<int>::of(&QComboBox::activated), this, [this] { applyZoomText(); });
    connect(m_zoomCombo->lineEdit(), &QLineEdit::returnPressed, this, [this] { applyZoomText(); });
    tb->addAction(tr("Fit Width"), this, [this] { if (auto* v = view()) v->fitWidth(); });
    tb->addAction(tr("Fit Page"), this, [this] { if (auto* v = view()) v->fitPage(); });
    tb->addAction(tr("Rotate"), this, [this] { if (auto* v = view()) v->rotateBy(90); });
    tb->addSeparator();

    auto* tools = new QActionGroup(this);
    m_actSelect = tb->addAction(tr("Select"));
    m_actHand = tb->addAction(tr("Hand"));
    for (QAction* a : {m_actSelect, m_actHand}) { a->setCheckable(true); tools->addAction(a); }
    m_actSelect->setChecked(true);
    m_actSelect->setToolTip(tr("Select tool: drag to select text, double-click a word, triple-click a line"));
    m_actHand->setToolTip(tr("Hand tool: drag to scroll"));
    connect(m_actSelect, &QAction::triggered, this, [this] { if (auto* v = view()) v->setTool(PageView::Tool::Select); });
    connect(m_actHand, &QAction::triggered, this, [this] { if (auto* v = view()) v->setTool(PageView::Tool::Hand); });
    tb->addSeparator();
    tb->addAction(tr("Find"), this, [this] { if (auto* t = current()) t->showFindBar(); });
}

void MainWindow::applyZoomText()
{
    auto* v = view();
    if (!v) return;
    QString t = m_zoomCombo->currentText();
    t.remove('%');
    bool ok = false;
    const double z = t.trimmed().toDouble(&ok);
    if (ok && z > 0) v->setZoom(z / 100.0);
    else updateStatus();
}

void MainWindow::openFiles(const QStringList& paths)
{
    for (const QString& path : paths) {
        bool found = false;
        for (int i = 0; i < m_tabs->count(); ++i) {
            auto* t = qobject_cast<DocumentTab*>(m_tabs->widget(i));
            if (t && QFileInfo(t->filePath()) == QFileInfo(path)) { m_tabs->setCurrentIndex(i); found = true; break; }
        }
        if (found) continue;

        auto* tab = new DocumentTab;
        tab->view()->setCacheBudgetMB(m_settings->value("cacheMB", 160).toInt());
        if (!tab->openFile(path)) { delete tab; continue; }
        tab->setSidePanelVisible(m_actSide->isChecked());
        connect(tab, &DocumentTab::statusChanged, this, &MainWindow::updateStatus);
        const int idx = m_tabs->addTab(tab, QFileInfo(path).fileName());
        m_tabs->setTabToolTip(idx, path);
        m_tabs->setCurrentIndex(idx);
        m_stack->setCurrentWidget(m_tabs);
        addRecent(path);
    }
    updateStatus();
}

void MainWindow::bringToFront()
{
    if (isMinimized()) setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    show();
    raise();
    activateWindow();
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
    auto* t = current();
    if (!t) return;
    const QString dst = QFileDialog::getSaveFileName(this, tr("Save a Copy"),
                          QFileInfo(t->filePath()).fileName(), tr("PDF files (*.pdf)"));
    if (dst.isEmpty()) return;
    if (QFileInfo(dst) == QFileInfo(t->filePath())) return;
    if (QFile::exists(dst)) QFile::remove(dst);
    if (!QFile::copy(t->filePath(), dst))
        QMessageBox::warning(this, tr("Save failed"), tr("Could not write:\n%1").arg(dst));
}

void MainWindow::printDoc()
{
    auto* v = view();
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
    delete w;   // frees the MuPDF document, page cache and thumbnails
    if (m_tabs->count() == 0) m_stack->setCurrentWidget(m_welcome);
    updateStatus();
}

void MainWindow::updateStatus()
{
    auto* v = view();
    if (!v) {
        m_pageLabel->setText(tr("No document"));
        setWindowTitle("AcrobatX PDF Studio");
        return;
    }
    const int p = v->currentPage() + 1, n = v->pageCount();
    m_pageLabel->setText(tr("Page %1 / %2").arg(p).arg(n));
    const QString zt = QString("%1%").arg(qRound(v->zoom() * 100));
    m_zoomLabel->setText(zt);
    {
        QSignalBlocker b1(m_pageSpin);
        m_pageSpin->setRange(1, n);
        m_pageSpin->setValue(p);
    }
    m_pageCount->setText(QString(" / %1 ").arg(n));
    {
        QSignalBlocker b2(m_zoomCombo);
        if (!m_zoomCombo->lineEdit()->hasFocus()) m_zoomCombo->setEditText(zt);
    }
    (v->tool() == PageView::Tool::Hand ? m_actHand : m_actSelect)->setChecked(true);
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
