#pragma once
#include <QMainWindow>
#include <QSettings>
#include <memory>

class QTabWidget;
class QStackedWidget;
class QLabel;
class QSpinBox;
class QComboBox;
class QAction;
class QMenu;
class DocumentTab;
class PageView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openFiles(const QStringList& paths);
    void bringToFront();

protected:
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private slots:
    void openDialog();
    void saveCopy();
    void printDoc();
    void closeTab(int index);
    void updateStatus();
    void setTheme(const QString& name);
    void toggleFullscreen();
    void about();

private:
    DocumentTab* current() const;
    PageView* view() const;
    void buildMenus();
    void buildToolbar();
    void addRecent(const QString& path);
    void rebuildRecentMenu();
    void applyTheme(const QString& name);
    void applyZoomText();

    std::unique_ptr<QSettings> m_settings;
    QStackedWidget* m_stack;
    QLabel* m_welcome;
    QTabWidget* m_tabs;
    QLabel *m_pageLabel, *m_zoomLabel, *m_pageCount;
    QSpinBox* m_pageSpin;
    QComboBox* m_zoomCombo;
    QAction *m_actSelect = nullptr, *m_actHand = nullptr, *m_actSide = nullptr;
    QMenu* m_recentMenu = nullptr;
    QString m_lastDir;
};
