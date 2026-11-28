#pragma once
#include <QString>
#include <QWidget>

class PageView;
class ThumbnailList;
class QLabel;
class QLineEdit;
class QListWidget;
class QSplitter;
class QTabWidget;
class QToolButton;
class QTreeWidget;
class QTimer;

// One open document: side panel (thumbnails / bookmarks / search results), find bar and the page view.
class DocumentTab : public QWidget {
    Q_OBJECT
public:
    explicit DocumentTab(QWidget* parent = nullptr);
    bool openFile(const QString& path);
    PageView* view() const { return m_view; }
    QString filePath() const;

    bool sidePanelVisible() const;
    void setSidePanelVisible(bool v);
    void showFindBar();
    void hideFindBar();
    void findNext();
    void findPrev();

signals:
    void statusChanged();

protected:
    bool eventFilter(QObject* obj, QEvent* ev) override;

private:
    void buildOutline();
    void runSearch();
    void updateFindStatus();

    PageView* m_view;
    QSplitter* m_split;
    QTabWidget* m_side;
    ThumbnailList* m_thumbs;
    QTreeWidget* m_outline;
    QWidget* m_resultsPage;
    QLabel* m_resultsInfo;
    QListWidget* m_results;

    QWidget* m_findBar;
    QLineEdit* m_findEdit;
    QLabel* m_findStatus;
    QTimer* m_findTimer;
    QString m_lastSearched;
};
