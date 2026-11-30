// PagesPayments.cpp - Payments & Revenue page of the Admin Portal.
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

#include "Pages.h"
#include "UiHelpers.h"

using namespace evara;

PaymentsPage::PaymentsPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    auto *panels = new QHBoxLayout;
    panels->setSpacing(12);
    panels->addWidget(ui::indicator("Revenue (Confirmed registrations, Rs)", &m_revenue, this));
    panels->addWidget(ui::indicator("Confirmed / Pending / Cancelled", &m_registrations, this));
    panels->addWidget(ui::indicator("Payments: success / failed / cancelled", &m_payments, this));
    panels->addWidget(ui::indicator("Simulated refunds (Rs)", &m_refunds, this));
    root->addLayout(panels);

    m_events = ui::makeTable(this);
    auto *el = new QVBoxLayout;
    el->addWidget(m_events);
    root->addWidget(ui::group("Event-wise registrations and revenue", el, this), 3);

    m_paymentLog = ui::makeTable(this);
    auto *pl = new QVBoxLayout;
    pl->addWidget(m_paymentLog);

    m_report = ui::textView(this);
    QPushButton *check = ui::button("Check consistency", this);
    auto *rl = new QVBoxLayout;
    rl->addWidget(check);
    rl->addWidget(m_report, 1);

    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(12);
    bottom->addWidget(ui::group("Payment log (payments.dat, newest first; all payments are simulated)", pl, this), 3);
    bottom->addWidget(ui::group("Registration / payment / seat consistency", rl, this), 2);
    root->addLayout(bottom, 3);

    connect(check, &QPushButton::clicked, this, [this]() {
        std::vector<std::string> lines;
        bool ok = m_db->integrityReport(lines);
        QStringList text;
        for (size_t i = 0; i < lines.size(); ++i) text << ui::q(lines[i]);
        m_report->setPlainText(text.join("\n"));
        m_db->noteResult("Cross-file consistency", ok ? "no problem found" : "PROBLEMS FOUND");
    });
    m_report->setPlainText("Revenue counts the amount of every Confirmed registration.\n"
                           "Cancelling a paid registration removes it from revenue and adds a simulated 'Refunded' entry to the log.\n\n"
                           "Press 'Check consistency' to compare registrations, payments, tickets, events and seats.");
}

void PaymentsPage::refresh()
{
    RevenueSummary rs = m_db->revenueSummary();
    m_revenue->setText(ui::rupees(rs.revenuePaise));
    m_registrations->setText(QString("%1 / %2 / %3").arg(rs.confirmed).arg(rs.pending).arg(rs.cancelled));
    m_payments->setText(QString("%1 / %2 / %3").arg(rs.paymentsSuccess).arg(rs.paymentsFailed).arg(rs.paymentsCancelled));
    m_refunds->setText(ui::rupees(rs.refundedPaise));

    QList<QStringList> rows;
    std::vector<EventStat> stats = m_db->eventStats();
    for (size_t i = 0; i < stats.size() && i < 3000; ++i)
        rows << (QStringList() << ui::q(stats[i].event.name) << ui::q(stats[i].event.date)
                               << QString::number(stats[i].event.capacity) << QString::number(stats[i].confirmed)
                               << QString::number(stats[i].pending) << QString::number(stats[i].cancelled)
                               << QString::number(stats[i].seatsLeft) << ui::rupees(stats[i].revenuePaise));
    ui::fillTable(m_events, QStringList() << "Event" << "Date" << "Capacity" << "Confirmed" << "Pending" << "Cancelled"
                                          << "Seats left" << "Revenue (Rs)", rows);

    Table log = m_db->paymentsTable();
    std::reverse(log.rows.begin(), log.rows.end());
    ui::fillTable(m_paymentLog, log);
    ui::colorStatusColumn(m_paymentLog, 5);
}
