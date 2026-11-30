#include "mainwindow.h"

#include <QApplication>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QResizeEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "Pages.h"
#include "UiHelpers.h"

MainWindow::MainWindow(evara::Database *db, QWidget *parent)
    : QMainWindow(parent), m_db(db)
{
    setWindowTitle("EVARA Admin Portal - Event Registration and Ticket Management System");
    resize(1240, 800);
    setMinimumSize(1000, 640);

    buildLayout();
    setStyleSheet(ui::styleSheet());

    // Automatic lock: after 15 minutes without mouse or keyboard activity the rights are dropped.
    m_idleTimer = new QTimer(this);
    m_idleTimer->setSingleShot(true);
    m_idleTimer->setInterval(15 * 60 * 1000);
    connect(m_idleTimer, &QTimer::timeout, this, [this]() { lockNow("The Admin Portal was locked after 15 minutes without activity."); });
    m_idleTimer->start();
    qApp->installEventFilter(this);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this);
    m_db->dropAdmin();                                    // no administrator rights remain after the window is gone
}

bool MainWindow::eventFilter(QObject *obj, QEvent *ev)
{
    switch (ev->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::KeyPress:
    case QEvent::Wheel:
        if (m_idleTimer) m_idleTimer->start();
        break;
    default:
        break;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void MainWindow::updateNavSpacing()
{
    // Use the free height of the sidebar: rows are between 40 and 58 pixels high, so the menu is
    // airy on a large window and still fits (no scrolling) on a smaller one.
    int count = m_navList->count();
    if (count == 0) return;
    int h = m_navList->viewport()->height() / count;
    if (h < 40) h = 40;
    if (h > 58) h = 58;
    for (int i = 0; i < count; ++i) m_navList->item(i)->setSizeHint(QSize(0, h));
}

void MainWindow::resizeEvent(QResizeEvent *ev)
{
    QMainWindow::resizeEvent(ev);
    updateNavSpacing();
}

void MainWindow::lockNow(const QString &reason)
{
    m_db->dropAdmin();
    QMessageBox::information(this, "EVARA Admin", reason + "\nStart EVARA_Admin again and log in.");
    close();
}

void MainWindow::buildLayout()
{
    auto *central = new QWidget(this);
    auto *rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ---- Left sidebar ----
    auto *sidebar = new QWidget(central);
    sidebar->setObjectName("sidebar");
    sidebar->setFixedWidth(250);

    auto *sideLayout = new QVBoxLayout(sidebar);
    sideLayout->setContentsMargins(0, 0, 0, 0);
    sideLayout->setSpacing(0);

    auto *logo = new QLabel("EVARA", sidebar);
    logo->setObjectName("logo");
    auto *tagline = new QLabel("Administrator Portal", sidebar);
    tagline->setObjectName("tagline");

    m_navList = new QListWidget(sidebar);
    m_navList->setObjectName("navList");
    m_navList->setFocusPolicy(Qt::NoFocus);
    m_navList->setFrameShape(QFrame::NoFrame);

    QPushButton *logout = ui::button("Log out", sidebar, true);
    logout->setStyleSheet("QPushButton { margin: 10px 24px 14px 24px; }");
    connect(logout, &QPushButton::clicked, this, [this]() { m_db->dropAdmin(); close(); });

    sideLayout->addWidget(logo);
    sideLayout->addWidget(tagline);
    sideLayout->addWidget(m_navList, 1);
    sideLayout->addWidget(logout);

    // ---- Right side: stacked pages ----
    m_pages = new QStackedWidget(central);
    m_pages->setObjectName("pages");

    rootLayout->addWidget(sidebar);
    rootLayout->addWidget(m_pages, 1);
    setCentralWidget(central);

    // ---- The 13 pages, in sidebar order ----
    addPage("Dashboard", "Operational overview of EVARA records and data files.",
            new DashboardPage(m_db, [this](int row) { m_navList->setCurrentRow(row); }));
    addPage("Events", "Create and manage events. Students see every change immediately.",
            new EventsPage(m_db));
    addPage("Participants", "Search participants, then add or edit records at the bottom.",
            new ParticipantsPage(m_db));
    addPage("Registrations & Tickets", "All registrations and tickets, including those made by students.",
            new RegistrationsPage(m_db));
    addPage("File Access", "Sequential, direct (random) and indexed sequential access to the data files.",
            new FileAccessPage(m_db));
    addPage("Search", "Linear and binary search on IDs and secondary fields.",
            new SearchPage(m_db));
    addPage("Sorting & Heap Sort", "Sort records with Heap Sort and compare the original and sorted order.",
            new SortingPage(m_db));
    addPage("Buffer Processing", "Read the registrations file through a buffer and count the read requests.",
            new BufferPage(m_db));
    addPage("File Matching & Merging", "Match related files by key and merge sorted runs with a multi-way merge.",
            new MatchMergePage(m_db));
    addPage("Index Management", "Primary, secondary and multilevel indexes, B-Tree and B+ Tree.",
            new IndexPage(m_db));
    addPage("Payments & Revenue", "Simulated payments, event-wise statistics and revenue summary.",
            new PaymentsPage(m_db));
    addPage("Reports & File Stats", "Record counts, file sizes and the results of the file operations.",
            new ReportsPage(m_db));
    addPage("About", "About EVARA and where each File Structures concept is implemented.",
            new AboutPage(m_db));

    // When another row is selected: re-read changed files, show that page and let it reload its data.
    connect(m_navList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= static_cast<int>(m_pageObjects.size())) return;
        m_db->refreshFromDisk();
        m_pages->setCurrentIndex(row);
        m_pageObjects[static_cast<size_t>(row)]->refresh();
    });
    m_pages->setCurrentIndex(0);
    m_pageObjects[0]->refresh();
    m_navList->setCurrentRow(0);
    QTimer::singleShot(0, this, [this]() { updateNavSpacing(); });
}

void MainWindow::addPage(const QString &title, const QString &subtitle, PageBase *content)
{
    m_navList->addItem(title);                            // sidebar entry

    auto *page = new QWidget;                             // heading + subtitle + content
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, 22, 28, 22);
    layout->setSpacing(6);

    auto *heading = new QLabel(title, page);
    heading->setObjectName("pageTitle");
    auto *text = new QLabel(subtitle, page);
    text->setObjectName("pageText");
    text->setWordWrap(true);

    layout->addWidget(heading);
    layout->addWidget(text);
    layout->addSpacing(8);
    layout->addWidget(content, 1);

    m_pages->addWidget(page);
    m_pageObjects.push_back(content);
}
