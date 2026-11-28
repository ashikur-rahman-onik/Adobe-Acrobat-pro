#pragma once
#include <QMainWindow>
#include <QSettings>
#include <memory>

class QTabWidget;
class QLabel;
class QLineEdit;
class QSpinBox;
class QMenu;
class PageView;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void openFiles(const QStringList& paths);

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
    PageView* current() const;
    void buildMenus();
    void buildToolbar();
    void addRecent(const QString& path);
    void rebuildRecentMenu();
    void applyTheme(const QString& name);

    std::unique_ptr<QSettings> m_settings;
    QTabWidget* m_tabs;
    QLabel *m_pageLabel, *m_zoomLabel;
    QSpinBox* m_pageSpin;
    QLineEdit* m_search;
    QMenu* m_recentMenu = nullptr;
    QString m_lastDir;
};
