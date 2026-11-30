#ifndef STUDENTWINDOW_H
#define STUDENTWINDOW_H

#include <QMainWindow>

#include "StudentService.h"

class QStackedWidget;
class QTimer;
class QPushButton;
class DiscoverPage;
class MyRegistrationsPage;

// The STUDENT PORTAL window: a top navigation bar and three pages. It has no administrator functions.
class StudentWindow : public QMainWindow
{
public:
    explicit StudentWindow(evara::StudentService *svc, QWidget *parent = nullptr);

private:
    void showPage(int index);

    evara::StudentService *m_svc;
    QStackedWidget *m_pages;
    DiscoverPage *m_discover;
    MyRegistrationsPage *m_mine;
    QPushButton *m_tabs[3];
    QTimer *m_timer;
};

#endif // STUDENTWINDOW_H
