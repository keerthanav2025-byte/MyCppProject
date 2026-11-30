#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <vector>

#include "Database.h"

class QEvent;
class QResizeEvent;
class QListWidget;
class QStackedWidget;
class QTimer;
class PageBase;

// The ADMIN PORTAL window. It is only created after a successful administrator login.
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(evara::Database *db, QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;   // restarts the idle timer on user activity
    void resizeEvent(QResizeEvent *ev) override;           // keeps the sidebar rows evenly spaced

private:
    void buildLayout();                                   // sidebar + page area + all pages
    void addPage(const QString &title, const QString &subtitle, PageBase *content);
    void lockNow(const QString &reason);                  // drops the administrator rights and closes
    void updateNavSpacing();                              // sidebar row height follows the window height

    evara::Database *m_db;
    QListWidget *m_navList = nullptr;                     // left navigation list
    QStackedWidget *m_pages = nullptr;                    // shows one page at a time
    std::vector<PageBase *> m_pageObjects;                // same order as the sidebar
    QTimer *m_idleTimer = nullptr;                        // 15 minutes without activity -> lock
};

#endif // MAINWINDOW_H
