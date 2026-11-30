#include "StudentWindow.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

#include "StudentPages.h"
#include "UiHelpers.h"

StudentWindow::StudentWindow(evara::StudentService *svc, QWidget *parent) : QMainWindow(parent), m_svc(svc)
{
    setWindowTitle("EVARA - Student Portal");
    resize(1150, 780);
    setMinimumSize(940, 600);

    auto *root = new QWidget(this);
    root->setObjectName("studentRoot");
    auto *layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // ---- header: brand, navigation tabs, simulation notice ----
    auto *header = new QFrame(root);
    header->setObjectName("studentHeader");
    auto *hl = new QHBoxLayout(header);
    hl->setContentsMargins(26, 8, 26, 0);
    hl->setSpacing(6);
    auto *brandBox = new QVBoxLayout;
    brandBox->setSpacing(0);
    auto *brand = new QLabel("EVARA", header);
    brand->setObjectName("brand");
    auto *sub = new QLabel("STUDENT PORTAL", header);
    sub->setObjectName("brandSub");
    brandBox->addWidget(brand);
    brandBox->addWidget(sub);
    hl->addLayout(brandBox);
    hl->addSpacing(30);

    const char *names[] = {"Discover Events", "My Registrations", "How it works"};
    auto *group = new QButtonGroup(this);
    group->setExclusive(true);
    for (int i = 0; i < 3; ++i) {
        m_tabs[i] = new QPushButton(names[i], header);
        m_tabs[i]->setObjectName("navTab");
        m_tabs[i]->setCheckable(true);
        m_tabs[i]->setCursor(Qt::PointingHandCursor);
        group->addButton(m_tabs[i]);
        hl->addWidget(m_tabs[i]);
        connect(m_tabs[i], &QPushButton::clicked, this, [this, i]() { showPage(i); });
    }
    hl->addStretch(1);
    auto *notice = new QLabel("Payments are simulated - no real money", header);
    notice->setObjectName("simNotice");
    hl->addWidget(notice);
    layout->addWidget(header);

    // ---- pages ----
    m_pages = new QStackedWidget(root);
    m_pages->setObjectName("studentPages");
    m_discover = new DiscoverPage(m_svc, m_pages);
    m_mine = new MyRegistrationsPage(m_svc, m_pages);
    m_pages->addWidget(m_discover);
    m_pages->addWidget(m_mine);
    m_pages->addWidget(new HelpPage(m_pages));
    layout->addWidget(m_pages, 1);
    setCentralWidget(root);

    m_discover->onChanged = [this]() { m_mine->refresh(); };
    m_mine->onChanged = [this]() { m_discover->refresh(true); };

    m_tabs[0]->setChecked(true);
    showPage(0);

    // the event list follows changes made by the administrator (or other students) every few seconds
    m_timer = new QTimer(this);
    m_timer->setInterval(6000);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        if (m_pages->currentIndex() == 0) m_discover->refresh(false);
    });
    m_timer->start();

    setStyleSheet(ui::studentStyleSheet());
}

void StudentWindow::showPage(int index)
{
    m_pages->setCurrentIndex(index);
    if (index == 0) m_discover->refresh(true);
    else if (index == 1) m_mine->refresh();
}
