#include "StudentPages.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QVBoxLayout>

#include "RegistrationDialog.h"
#include "TicketWidget.h"
#include "UiHelpers.h"

using namespace evara;

// ======================================================================= Discover
DiscoverPage::DiscoverPage(StudentService *svc, QWidget *parent) : QWidget(parent), m_svc(svc)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(26, 18, 26, 12);
    root->setSpacing(10);

    auto *title = new QLabel("Upcoming events", this);
    title->setObjectName("pageTitle");
    root->addWidget(title);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(10);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Search by event name, venue or description");
    m_category = new QComboBox(this);
    m_category->addItem("All categories");
    std::vector<std::string> cats = StudentService::categories();
    for (size_t i = 0; i < cats.size(); ++i) m_category->addItem(ui::q(cats[i]));
    m_sort = new QComboBox(this);
    m_sort->addItems(QStringList() << "Soonest first" << "Name (A to Z)" << "Price (low to high)");
    m_available = new QCheckBox("Only events with seats left", this);
    bar->addWidget(m_search, 1);
    bar->addWidget(m_category);
    bar->addWidget(m_sort);
    bar->addWidget(m_available);
    root->addLayout(bar);

    m_count = ui::note("", this);
    root->addWidget(m_count);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_host = new QWidget;
    m_host->setObjectName("cardHost");
    m_grid = new QGridLayout(m_host);
    m_grid->setSpacing(14);
    m_grid->setContentsMargins(0, 0, 0, 0);
    scroll->setWidget(m_host);
    root->addWidget(scroll, 1);

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &) { refresh(true); });
    connect(m_category, &QComboBox::currentIndexChanged, this, [this](int) { refresh(true); });
    connect(m_sort, &QComboBox::currentIndexChanged, this, [this](int) { refresh(true); });
    connect(m_available, &QCheckBox::toggled, this, [this](bool) { refresh(true); });
    refresh(true);
}

void DiscoverPage::refresh(bool force)
{
    EventQuery q;
    q.text = ui::s(m_search->text().trimmed());
    q.category = m_category->currentIndex() == 0 ? std::string() : ui::s(m_category->currentText());
    q.onlyAvailable = m_available->isChecked();
    q.sort = m_sort->currentIndex() == 1 ? EventQuery::ByName : (m_sort->currentIndex() == 2 ? EventQuery::ByPrice : EventQuery::ByDate);
    std::vector<EventView> views = m_svc->browseEvents(q);

    // rebuild only when something visible changed (the page refreshes itself every few seconds)
    QString signature;
    for (size_t i = 0; i < views.size(); ++i)
        signature += QString::number(views[i].event.id) + ":" + QString::number(views[i].seatsLeft) + ":" +
                     ui::q(views[i].event.name) + ":" + ui::q(views[i].event.date) + ":" +
                     QString::number(views[i].event.pricePaise) + ":" + ui::q(views[i].info.category) + ":" +
                     ui::q(views[i].info.description) + ";";
    if (!force && signature == m_signature) return;
    m_signature = signature;

    while (QLayoutItem *item = m_grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    m_count->setText(views.empty() ? QString("No events match your search.")
                                   : QString("%1 event(s) found. Click \"View and register\" on a card to begin.").arg(views.size()));
    const int columns = 3;
    for (size_t i = 0; i < views.size(); ++i)
        m_grid->addWidget(makeCard(views[i]), static_cast<int>(i) / columns, static_cast<int>(i) % columns);
    for (int c = 0; c < columns; ++c) m_grid->setColumnStretch(c, 1);
    m_grid->setRowStretch(static_cast<int>(views.size()) / columns + 1, 1);
}

QFrame *DiscoverPage::makeCard(const EventView &v)
{
    auto *card = new QFrame(m_host);
    card->setObjectName("eventCard");
    card->setMinimumWidth(250);
    auto *l = new QVBoxLayout(card);
    l->setContentsMargins(14, 12, 14, 12);
    l->setSpacing(6);

    auto *top = new QHBoxLayout;
    auto *badge = new QLabel(ui::q(v.info.category), card);
    badge->setObjectName("badge");
    auto *date = new QLabel(ui::q(v.event.date), card);
    date->setObjectName("cardDate");
    top->addWidget(badge);
    top->addStretch(1);
    top->addWidget(date);
    l->addLayout(top);

    auto *name = new QLabel(ui::q(v.event.name), card);
    name->setObjectName("cardTitle");
    name->setWordWrap(true);
    l->addWidget(name);

    auto *meta = new QLabel("Venue: " + ui::q(v.event.venue), card);
    meta->setObjectName("cardMeta");
    meta->setWordWrap(true);
    l->addWidget(meta);

    QString desc = ui::q(v.info.description);
    if (desc.size() > 110) desc = desc.left(107) + "...";
    auto *d = new QLabel(desc.isEmpty() ? QString("No description yet.") : desc, card);
    d->setObjectName("cardDesc");
    d->setWordWrap(true);
    l->addWidget(d, 1);

    auto *info = new QHBoxLayout;
    auto *price = new QLabel(v.event.pricePaise == 0 ? QString("Free") : "from Rs. " + ui::q(formatRupees(v.event.pricePaise)), card);
    price->setObjectName("cardPrice");
    auto *seats = new QLabel(card);
    if (v.seatsLeft == 0) { seats->setObjectName("seatsOut"); seats->setText("Sold out"); }
    else if (v.seatsLeft <= 10) { seats->setObjectName("seatsLow"); seats->setText(QString("Only %1 seats left").arg(v.seatsLeft)); }
    else { seats->setObjectName("seatsOk"); seats->setText(QString("%1 seats left").arg(v.seatsLeft)); }
    info->addWidget(price);
    info->addStretch(1);
    info->addWidget(seats);
    l->addLayout(info);

    int id = v.event.id;
    QPushButton *open = ui::button(v.seatsLeft == 0 ? "View details" : "View and register", card, v.seatsLeft == 0);
    connect(open, &QPushButton::clicked, this, [this, id]() { openEvent(id); });
    l->addWidget(open);
    return card;
}

void DiscoverPage::openEvent(int eventId)
{
    RegistrationDialog dlg(m_svc, eventId, this);
    dlg.exec();
    refresh(true);
    if (onChanged) onChanged();
}

// =================================================================== My registrations
MyRegistrationsPage::MyRegistrationsPage(StudentService *svc, QWidget *parent) : QWidget(parent), m_svc(svc)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(26, 18, 26, 12);
    root->setSpacing(10);
    auto *title = new QLabel("My registrations", this);
    title->setObjectName("pageTitle");
    root->addWidget(title);

    // ---- step 1: verification ----
    auto *verifyGroup = new QGroupBox("Verify yourself", this);
    m_verifyBox = verifyGroup;
    auto *vl = new QVBoxLayout(verifyGroup);
    auto *form = new QHBoxLayout;
    form->setSpacing(10);
    m_email = new QLineEdit(verifyGroup);
    m_email->setPlaceholderText("Email used for registration");
    m_phone = new QLineEdit(verifyGroup);
    m_phone->setPlaceholderText("Phone number used for registration");
    QPushButton *go = ui::button("Show my registrations", verifyGroup);
    form->addWidget(m_email, 2);
    form->addWidget(m_phone, 2);
    form->addWidget(go);
    m_message = new QLabel("", verifyGroup);
    m_message->setObjectName("errorText");
    m_message->setWordWrap(true);
    vl->addLayout(form);
    vl->addWidget(m_message);
    vl->addWidget(ui::note("To protect your registrations, enter BOTH the email and the phone number you registered with. "
                           "After several wrong attempts the page waits before trying again.", verifyGroup));
    verifyGroup->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);   // do not stretch the form over the page
    root->addWidget(verifyGroup);

    // ---- step 2: the registrations ----
    m_resultBox = new QWidget(this);
    auto *rl = new QVBoxLayout(m_resultBox);
    rl->setContentsMargins(0, 0, 0, 0);
    auto *who = new QHBoxLayout;
    m_who = new QLabel("", m_resultBox);
    m_who->setObjectName("okText");
    QPushButton *logoutBtn = ui::button("Log out", m_resultBox, true);
    who->addWidget(m_who, 1);
    who->addWidget(logoutBtn);
    rl->addLayout(who);
    m_table = ui::makeTable(m_resultBox);
    rl->addWidget(m_table, 1);
    auto *actions = new QHBoxLayout;
    m_ticketBtn = ui::button("View ticket", m_resultBox);
    m_payBtn = ui::button("Pay now", m_resultBox);
    m_cancelBtn = ui::button("Cancel registration", m_resultBox, true);
    actions->addWidget(m_ticketBtn);
    actions->addWidget(m_payBtn);
    actions->addWidget(m_cancelBtn);
    actions->addStretch(1);
    rl->addLayout(actions);
    rl->addWidget(ui::note("Pending = seat held, waiting for payment (no ticket yet). Confirmed = paid, ticket valid. "
                           "Cancelled = seat released, ticket void.", m_resultBox));
    root->addWidget(m_resultBox, 1);
    m_resultBox->setVisible(false);
    m_spacer = new QWidget(this);                    // takes the free space while the verify form is shown
    root->addWidget(m_spacer, 1);

    connect(go, &QPushButton::clicked, this, [this]() { verify(); });
    connect(m_phone, &QLineEdit::returnPressed, this, [this]() { verify(); });
    connect(m_email, &QLineEdit::returnPressed, this, [this]() { verify(); });
    connect(logoutBtn, &QPushButton::clicked, this, [this]() { logout(); });
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() { updateButtons(); });

    connect(m_ticketBtn, &QPushButton::clicked, this, [this]() {
        TicketView t;
        std::string err;
        if (!m_svc->ticket(m_participantId, selectedRegistration(), t, err)) { ui::warn(this, ui::q(err)); return; }
        TicketDialog dlg(t, this);
        dlg.exec();
    });
    connect(m_payBtn, &QPushButton::clicked, this, [this]() {
        MyRegistration mr;
        if (!m_svc->myRegistration(m_participantId, selectedRegistration(), mr) || mr.reg.status != "Pending") {
            reload();
            return;
        }
        RegistrationDialog dlg(m_svc, mr.reg, this);
        dlg.exec();
        reload();
        if (onChanged) onChanged();
    });
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        int id = selectedRegistration();
        if (id < 0) return;
        if (!ui::confirm(this, "Cancel this registration? Your seat will be released and the ticket (if any) becomes void.")) return;
        std::string err;
        if (!m_svc->cancel(m_participantId, id, err)) { ui::warn(this, ui::q(err)); return; }
        reload();
        if (onChanged) onChanged();
    });
}

void MyRegistrationsPage::refresh()
{
    if (m_participantId != 0) reload();
}

void MyRegistrationsPage::verify()
{
    std::string msg;
    int32_t pid = 0;
    if (!m_svc->verify(ui::s(m_email->text().trimmed()), ui::s(m_phone->text().trimmed()), pid, msg)) {
        m_message->setText(ui::q(msg));
        return;
    }
    m_participantId = pid;
    std::string name;
    m_svc->participantName(pid, name);
    m_who->setText("Showing registrations of " + ui::q(name) + " (" + m_email->text().trimmed() + ")");
    m_phone->clear();
    m_message->clear();
    m_verifyBox->setVisible(false);
    m_spacer->setVisible(false);
    m_resultBox->setVisible(true);
    reload();
}

void MyRegistrationsPage::logout()
{
    m_participantId = 0;
    m_email->clear();
    m_phone->clear();
    m_message->clear();
    m_table->setRowCount(0);
    m_resultBox->setVisible(false);
    m_verifyBox->setVisible(true);
    m_spacer->setVisible(true);
}

void MyRegistrationsPage::reload()
{
    std::vector<MyRegistration> list = m_svc->myRegistrations(m_participantId);
    QList<QStringList> rows;
    for (size_t i = 0; i < list.size(); ++i) {
        const MyRegistration &m = list[i];
        rows << (QStringList() << QString::number(m.reg.id) << ui::q(m.event.name) << ui::q(m.event.date)
                               << ui::q(m.reg.ticketType) << ui::q(formatRupees(m.reg.amountPaise)) << ui::q(m.reg.status)
                               << ui::q(m.paymentText)
                               << (m.reg.status == "Confirmed" ? ui::q(m.reg.ticketId) : QString("-")));
    }
    ui::fillTable(m_table, QStringList() << "Reg. no." << "Event" << "Date" << "Type" << "Amount (Rs)" << "Status"
                                         << "Payment" << "Ticket ID", rows);
    ui::colorStatusColumn(m_table, 5);
    updateButtons();
}

int MyRegistrationsPage::selectedRegistration() const
{
    int r = m_table->currentRow();
    if (r < 0 || !m_table->item(r, 0)) return -1;
    return m_table->item(r, 0)->text().toInt();
}

QString MyRegistrationsPage::selectedStatus() const
{
    int r = m_table->currentRow();
    if (r < 0 || !m_table->item(r, 5)) return QString();
    return m_table->item(r, 5)->text();
}

void MyRegistrationsPage::updateButtons()
{
    QString s = selectedStatus();
    m_ticketBtn->setEnabled(s == "Confirmed");
    m_payBtn->setEnabled(s == "Pending");
    m_cancelBtn->setEnabled(s == "Pending" || s == "Confirmed");
}

// ============================================================================ Help
HelpPage::HelpPage(QWidget *parent) : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(26, 18, 26, 12);
    auto *title = new QLabel("How EVARA works", this);
    title->setObjectName("pageTitle");
    root->addWidget(title);
    auto *text = new QLabel(this);
    text->setTextFormat(Qt::RichText);
    text->setWordWrap(true);
    text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text->setText(
        "<ol style='font-size:14px'>"
        "<li><b>Discover</b> - open <i>Discover Events</i>, search or filter by category, and click an event card.</li>"
        "<li><b>Register</b> - read the event details, enter your name, email, phone number and college, then review.</li>"
        "<li><b>Pay (simulated)</b> - your seat is held and you complete a <b>simulated</b> payment. "
        "No real money is transferred and no card or bank details are asked for.</li>"
        "<li><b>Ticket</b> - after a successful payment you get a registration number and a unique ticket ID.</li>"
        "<li><b>My Registrations</b> - enter the same email and phone number to see your registrations, view tickets, "
        "finish a pending payment or cancel.</li></ol>"
        "<p><b>Seats and cancellations</b><br>A pending or confirmed registration takes a seat. Cancelling releases the seat and makes the ticket void.</p>"
        "<p><b>Privacy</b><br>You can only see registrations that match the email and phone number you enter. "
        "This is a college demonstration: in a real system a one-time code would be sent to your email.</p>");
    root->addWidget(text);
    root->addStretch(1);
}
