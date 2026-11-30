#include "TicketWidget.h"

#include <QClipboard>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

#include "UiHelpers.h"

QWidget *makeTicketCard(const evara::TicketView &t, QWidget *parent)
{
    auto *card = new QFrame(parent);
    card->setObjectName("ticket");
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(20, 14, 20, 14);
    layout->setSpacing(6);

    auto *head = new QHBoxLayout;
    auto *title = new QLabel("EVARA EVENT TICKET", card);
    title->setObjectName("ticketHead");
    auto *status = new QLabel(t.valid ? "VALID" : "VOID", card);
    status->setObjectName(t.valid ? "ticketValid" : "ticketVoid");
    head->addWidget(title);
    head->addStretch(1);
    head->addWidget(status);
    layout->addLayout(head);

    auto *event = new QLabel(ui::q(t.event.name), card);
    event->setObjectName("ticketEvent");
    event->setWordWrap(true);
    layout->addWidget(event);

    auto *id = new QLabel(ui::q(t.reg.ticketId), card);
    id->setObjectName("ticketId");
    layout->addWidget(id);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(30);
    grid->setVerticalSpacing(4);
    struct Item { QString key, value; };
    Item items[] = {
        {"NAME", ui::q(t.person.name)},
        {"EMAIL", ui::q(t.person.email)},
        {"DATE", ui::q(t.event.date)},
        {"VENUE", ui::q(t.event.venue)},
        {"TICKET TYPE", ui::q(t.reg.ticketType)},
        {"AMOUNT PAID (Rs)", ui::q(evara::formatRupees(t.reg.amountPaise))},
        {"REGISTRATION NO.", QString::number(t.reg.id)},
        {"PAYMENT REFERENCE (SIMULATED)", ui::q(t.paymentReference)},
    };
    for (int i = 0; i < 8; ++i) {
        auto *key = new QLabel(items[i].key, card);
        key->setObjectName("ticketKey");
        auto *val = new QLabel(items[i].value, card);
        val->setObjectName("ticketVal");
        val->setWordWrap(true);
        grid->addWidget(key, (i / 2) * 2, i % 2);
        grid->addWidget(val, (i / 2) * 2 + 1, i % 2);
    }
    layout->addLayout(grid);

    auto *foot = new QLabel("Demonstration ticket: the payment was simulated and no real money was transferred. "
                            "Show the ticket ID at the venue.", card);
    foot->setObjectName("statusNote");
    foot->setWordWrap(true);
    layout->addWidget(foot);
    return card;
}

TicketDialog::TicketDialog(const evara::TicketView &t, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("Your ticket");
    setMinimumWidth(520);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->addWidget(makeTicketCard(t, this));
    auto *row = new QHBoxLayout;
    QPushButton *copy = ui::button("Copy ticket ID", this, true);
    QPushButton *close = ui::button("Close", this);
    row->addStretch(1);
    row->addWidget(copy);
    row->addWidget(close);
    layout->addLayout(row);
    QString ticketId = ui::q(t.reg.ticketId);
    connect(copy, &QPushButton::clicked, this, [ticketId]() { QGuiApplication::clipboard()->setText(ticketId); });
    connect(close, &QPushButton::clicked, this, [this]() { accept(); });
}
