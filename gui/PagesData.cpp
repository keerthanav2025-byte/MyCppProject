// PagesData.cpp - Dashboard, Events, Participants, Registrations & Tickets.
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <map>

#include "Pages.h"
#include "UiHelpers.h"

using namespace evara;

// =============================================================== Dashboard
DashboardPage::DashboardPage(Database *db, std::function<void(int)> goTo, QWidget *parent)
    : PageBase(db, parent), m_goTo(goTo)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(12);

    // Row 1: four small indicators
    auto *indicators = new QHBoxLayout;
    indicators->setSpacing(12);
    indicators->addWidget(ui::indicator("Events", &m_events, this));
    indicators->addWidget(ui::indicator("Participants", &m_participants, this));
    indicators->addWidget(ui::indicator("Registrations", &m_registrations, this));
    indicators->addWidget(ui::indicator("Tickets issued (confirmed)", &m_tickets, this));
    root->addLayout(indicators);

    // Row 2: shortcuts
    auto *shortcuts = new QHBoxLayout;
    shortcuts->setSpacing(8);
    const char *names[] = {"Add event", "Add participant", "New registration", "Heap Sort", "Search", "Reports"};
    const int pages[] = {1, 2, 3, 6, 5, 11};
    for (int i = 0; i < 6; ++i) {
        QPushButton *b = ui::button(names[i], this, true);
        int page = pages[i];
        connect(b, &QPushButton::clicked, this, [this, page]() { m_goTo(page); });
        shortcuts->addWidget(b);
    }
    shortcuts->addStretch(1);
    QPushButton *gen = ui::button("Generate sample data", this);
    connect(gen, &QPushButton::clicked, this, [this]() {
        m_db->generateSample(8, 40, 120);
        refresh();
        ui::info(this, "Sample data added: 8 events, 40 participants and up to 120 registrations.");
    });
    shortcuts->addWidget(gen);
    root->addWidget(ui::group("Shortcuts", shortcuts, this));

    // Row 3: recent activity (left) and data files (right)
    auto *lower = new QHBoxLayout;
    lower->setSpacing(14);
    m_activity = new QListWidget(this);
    m_activity->setObjectName("activityList");
    m_activity->setFocusPolicy(Qt::NoFocus);
    auto *activityLayout = new QVBoxLayout;
    activityLayout->addWidget(m_activity);
    lower->addWidget(ui::group("Recent Activity", activityLayout, this), 2);

    m_files = ui::makeTable(this);
    auto *filesLayout = new QVBoxLayout;
    filesLayout->addWidget(m_files);
    filesLayout->addWidget(ui::note("Sizes are read from the real files in the data folder. "
                                    "Deleted records stay in the file until 'Compact files' is used on the Reports page.", this));
    lower->addWidget(ui::group("Data Files", filesLayout, this), 3);
    root->addLayout(lower, 1);
}

void DashboardPage::refresh()
{
    size_t confirmed = 0;
    std::vector<Registration> regs = m_db->registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i)
        if (regs[i].status == "Confirmed") ++confirmed;
    m_events->setText(QString::number(m_db->events.count()));
    m_participants->setText(QString::number(m_db->participants.count()));
    m_registrations->setText(QString::number(m_db->registrations.count()));
    m_tickets->setText(QString::number(confirmed));

    m_activity->clear();
    std::vector<std::string> act = m_db->recentActivity(40);
    for (size_t i = 0; i < act.size(); ++i) m_activity->addItem(ui::q(act[i]));
    if (act.empty()) m_activity->addItem("No activity yet.");

    QList<QStringList> rows;
    std::vector<FileStat> fs = m_db->fileStats();
    for (size_t i = 0; i < fs.size(); ++i)
        rows << (QStringList() << ui::q(fs[i].file) << ui::q(fs[i].kind) << QString::number(fs[i].active)
                               << QString::number(fs[i].deleted) << ui::bytesText(fs[i].bytes)
                               << ui::bytesText(fs[i].indexBytes));
    ui::fillTable(m_files, QStringList() << "File" << "Record type" << "Records" << "Deleted" << "File size" << "Index size", rows);
}

// ================================================================== Events
EventsPage::EventsPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(16);

    // ---- left: form ----
    auto *formBox = new QGroupBox("Event Details", this);
    formBox->setFixedWidth(360);
    auto *formBoxLayout = new QVBoxLayout(formBox);
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);

    m_id = new QLineEdit(formBox);
    m_id->setPlaceholderText("Assigned on save");
    m_id->setReadOnly(true);
    m_name = new QLineEdit(formBox);
    m_name->setPlaceholderText("e.g. Tech Fest 2026");
    m_category = new QComboBox(formBox);
    for (size_t i = 0; i < eventCategories().size(); ++i) m_category->addItem(ui::q(eventCategories()[i]));
    m_date = new QDateEdit(QDate::currentDate(), formBox);
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat("dd-MM-yyyy");
    m_venue = new QLineEdit(formBox);
    m_venue->setPlaceholderText("e.g. Main Auditorium");
    m_capacity = new QSpinBox(formBox);
    m_capacity->setRange(1, 100000);
    m_capacity->setValue(100);
    m_price = new QDoubleSpinBox(formBox);
    m_price->setRange(0.0, 1000000.0);
    m_price->setDecimals(2);
    m_price->setPrefix("Rs. ");
    m_description = new QPlainTextEdit(formBox);
    m_description->setPlaceholderText("Shown to students (up to 500 characters)");
    m_description->setMaximumHeight(90);

    form->addRow("Event ID", m_id);
    form->addRow("Name", m_name);
    form->addRow("Category", m_category);
    form->addRow("Date", m_date);
    form->addRow("Venue", m_venue);
    form->addRow("Capacity", m_capacity);
    form->addRow("Ticket price", m_price);
    form->addRow("Description", m_description);
    formBoxLayout->addLayout(form);
    formBoxLayout->addSpacing(8);

    auto *buttons = new QGridLayout;
    buttons->setSpacing(8);
    QPushButton *addBtn = ui::button("Add", formBox);
    QPushButton *updateBtn = ui::button("Update", formBox);
    QPushButton *deleteBtn = ui::button("Delete", formBox);
    QPushButton *clearBtn = ui::button("Clear", formBox, true);
    buttons->addWidget(addBtn, 0, 0);
    buttons->addWidget(updateBtn, 0, 1);
    buttons->addWidget(deleteBtn, 1, 0);
    buttons->addWidget(clearBtn, 1, 1);
    formBoxLayout->addLayout(buttons);
    formBoxLayout->addWidget(ui::note("Select a row to edit or delete it. Basic data is stored in events.dat (fixed-length); "
                                      "category and description in eventinfo.dat (variable-length). "
                                      "Students see changes immediately.", formBox));
    formBoxLayout->addStretch(1);

    // ---- right: table ----
    m_table = ui::makeTable(this);
    m_status = ui::note("", this);
    auto *tableLayout = new QVBoxLayout;
    tableLayout->addWidget(m_table, 1);
    tableLayout->addWidget(m_status);

    root->addWidget(formBox);
    root->addWidget(ui::group("Saved Events", tableLayout, this), 1);

    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() { onSelect(); });
    connect(clearBtn, &QPushButton::clicked, this, [this]() { clearForm(); m_table->clearSelection(); });

    connect(addBtn, &QPushButton::clicked, this, [this]() {
        Event e;
        EventInfo info;
        readForm(e, info);
        std::string err;
        if (!m_db->addEvent(e, info, err)) { ui::warn(this, ui::q(err)); return; }
        clearForm();
        reload("Event saved with ID " + QString::number(e.id) + ".");
    });
    connect(updateBtn, &QPushButton::clicked, this, [this]() {
        if (m_id->text().isEmpty()) { ui::warn(this, "Select an event in the table first."); return; }
        Event e;
        EventInfo info;
        readForm(e, info);
        e.id = m_id->text().toInt();
        std::string err;
        if (!m_db->updateEvent(e, info, err)) { ui::warn(this, ui::q(err)); return; }
        reload("Event " + QString::number(e.id) + " updated.");
    });
    connect(deleteBtn, &QPushButton::clicked, this, [this]() {
        if (m_id->text().isEmpty()) { ui::warn(this, "Select an event in the table first."); return; }
        int id = m_id->text().toInt();
        if (!ui::confirm(this, "Delete event " + QString::number(id) + "?")) return;
        std::string err;
        if (!m_db->deleteEvent(id, err)) { ui::warn(this, ui::q(err)); return; }
        clearForm();
        reload("Event " + QString::number(id) + " deleted.");
    });
    reload(QString());
}

void EventsPage::reload(const QString &message)
{
    QList<QStringList> rows;
    std::vector<EventStat> stats = m_db->eventStats();
    for (size_t i = 0; i < stats.size() && i < 3000; ++i) {
        const Event &e = stats[i].event;
        rows << (QStringList() << QString::number(e.id) << ui::q(e.name) << ui::q(m_db->infoFor(e.id).category)
                               << ui::q(e.date) << ui::q(e.venue) << QString::number(e.capacity)
                               << QString::number(stats[i].confirmed + stats[i].pending) << ui::q(formatRupees(e.pricePaise)));
    }
    ui::fillTable(m_table, QStringList() << "ID" << "Name" << "Category" << "Date" << "Venue" << "Capacity" << "Booked"
                                         << "Price (Rs)", rows);
    QString text = QString("%1 event(s). 'Booked' = Confirmed + Pending registrations. ").arg(m_db->events.count());
    m_status->setText(text + message);
}

void EventsPage::clearForm()
{
    m_id->clear();
    m_name->clear();
    m_venue->clear();
    m_category->setCurrentIndex(0);
    m_description->clear();
    m_date->setDate(QDate::currentDate());
    m_capacity->setValue(100);
    m_price->setValue(0.0);
    m_name->setFocus();
}

void EventsPage::readForm(Event &e, EventInfo &info) const
{
    e.name = ui::s(m_name->text().trimmed());
    e.date = ui::s(m_date->date().toString("yyyy-MM-dd"));
    e.venue = ui::s(m_venue->text().trimmed());
    e.capacity = m_capacity->value();
    e.pricePaise = rupeesToPaise(m_price->value());
    info.category = ui::s(m_category->currentText());
    info.description = ui::s(m_description->toPlainText().trimmed());
}

void EventsPage::onSelect()
{
    int r = m_table->currentRow();
    if (r < 0 || !m_table->item(r, 0)) return;
    auto cell = [&](int c) { return m_table->item(r, c) ? m_table->item(r, c)->text() : QString(); };
    m_id->setText(cell(0));
    m_name->setText(cell(1));
    int ci = m_category->findText(cell(2));
    m_category->setCurrentIndex(ci < 0 ? 0 : ci);
    m_date->setDate(QDate::fromString(cell(3), "yyyy-MM-dd"));
    m_venue->setText(cell(4));
    m_capacity->setValue(cell(5).toInt());
    m_price->setValue(cell(7).toDouble());
    m_description->setPlainText(ui::q(m_db->infoFor(cell(0).toInt()).description));
}

// ============================================================ Participants
ParticipantsPage::ParticipantsPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // ---- top: search bar ----
    auto *bar = new QHBoxLayout;
    bar->setSpacing(8);
    m_searchMode = new QComboBox(this);
    m_searchMode->addItems(QStringList() << "Name starts with (secondary index)" << "Participant ID (primary index)");
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Type a name or an ID and press Search");
    QPushButton *searchBtn = ui::button("Search", this);
    QPushButton *allBtn = ui::button("Show all", this, true);
    bar->addWidget(m_searchMode);
    bar->addWidget(m_searchEdit, 1);
    bar->addWidget(searchBtn);
    bar->addWidget(allBtn);
    root->addWidget(ui::group("Find participants", bar, this));

    // ---- middle: table ----
    m_table = ui::makeTable(this);
    m_status = ui::note("", this);
    auto *tableLayout = new QVBoxLayout;
    tableLayout->addWidget(m_table, 1);
    tableLayout->addWidget(m_status);
    root->addWidget(ui::group("Participants (participants.dat, variable-length records)", tableLayout, this), 1);

    // ---- bottom: record form in a row ----
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(6);
    m_id = new QLineEdit(this);
    m_id->setReadOnly(true);
    m_id->setPlaceholderText("Assigned on save");
    m_name = new QLineEdit(this);
    m_email = new QLineEdit(this);
    m_phone = new QLineEdit(this);
    m_phone->setPlaceholderText("10 digits");
    m_college = new QLineEdit(this);
    grid->addWidget(new QLabel("ID", this), 0, 0);
    grid->addWidget(new QLabel("Name", this), 0, 1);
    grid->addWidget(new QLabel("Email", this), 0, 2);
    grid->addWidget(new QLabel("Phone", this), 0, 3);
    grid->addWidget(new QLabel("College", this), 0, 4);
    grid->addWidget(m_id, 1, 0);
    grid->addWidget(m_name, 1, 1);
    grid->addWidget(m_email, 1, 2);
    grid->addWidget(m_phone, 1, 3);
    grid->addWidget(m_college, 1, 4);
    grid->setColumnStretch(1, 2);
    grid->setColumnStretch(2, 3);
    grid->setColumnStretch(3, 2);
    grid->setColumnStretch(4, 2);
    grid->setColumnMinimumWidth(0, 90);

    QPushButton *addBtn = ui::button("Add", this);
    QPushButton *updateBtn = ui::button("Update", this);
    QPushButton *deleteBtn = ui::button("Delete", this);
    QPushButton *clearBtn = ui::button("Clear", this, true);
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(addBtn);
    btnRow->addWidget(updateBtn);
    btnRow->addWidget(deleteBtn);
    btnRow->addWidget(clearBtn);
    btnRow->addStretch(1);
    auto *formLayout = new QVBoxLayout;
    formLayout->addLayout(grid);
    formLayout->addLayout(btnRow);
    root->addWidget(ui::group("Participant record", formLayout, this));

    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this]() { onSelect(); });
    connect(allBtn, &QPushButton::clicked, this, [this]() { m_searchEdit->clear(); showAll(); });
    connect(searchBtn, &QPushButton::clicked, this, [this]() { search(); });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this]() { search(); });
    connect(clearBtn, &QPushButton::clicked, this, [this]() { clearForm(); m_table->clearSelection(); });
    connect(addBtn, &QPushButton::clicked, this, [this]() {
        Participant p;
        readForm(p);
        std::string err;
        if (!m_db->addParticipant(p, err)) { ui::warn(this, ui::q(err)); return; }
        clearForm();
        showAll();
        m_status->setText("Participant saved with ID " + QString::number(p.id) + ".");
    });
    connect(updateBtn, &QPushButton::clicked, this, [this]() {
        if (m_id->text().isEmpty()) { ui::warn(this, "Select a participant in the table first."); return; }
        Participant p;
        readForm(p);
        p.id = m_id->text().toInt();
        std::string err;
        if (!m_db->updateParticipant(p, err)) { ui::warn(this, ui::q(err)); return; }
        showAll();
        m_status->setText("Participant " + QString::number(p.id) + " updated.");
    });
    connect(deleteBtn, &QPushButton::clicked, this, [this]() {
        if (m_id->text().isEmpty()) { ui::warn(this, "Select a participant in the table first."); return; }
        int id = m_id->text().toInt();
        if (!ui::confirm(this, "Delete participant " + QString::number(id) + "?")) return;
        std::string err;
        if (!m_db->deleteParticipant(id, err)) { ui::warn(this, ui::q(err)); return; }
        clearForm();
        showAll();
        m_status->setText("Participant " + QString::number(id) + " deleted.");
    });
    showAll();
}

void ParticipantsPage::showAll()
{
    ui::fillTable(m_table, m_db->table(Entity::Participants, true));
    m_status->setText(QString("%1 participant(s) in the file.").arg(m_db->participants.count()));
}

void ParticipantsPage::search()
{
    QString text = m_searchEdit->text().trimmed();
    if (text.isEmpty()) { showAll(); return; }
    Table t = emptyTable(Entity::Participants);
    QString how;
    if (m_searchMode->currentIndex() == 0) {
        std::vector<Participant> found = m_db->participants.findByPrefix(ui::s(text));
        for (size_t i = 0; i < found.size(); ++i) t.rows.push_back(toRow(found[i]));
        how = QString("Secondary index (name): %1 record(s) start with \"%2\".").arg(found.size()).arg(text);
    } else {
        bool ok = false;
        int id = text.toInt(&ok);
        if (!ok) { ui::warn(this, "Enter a whole number for an ID search."); return; }
        int comparisons = 0;
        Participant p;
        if (m_db->participants.get(id, p, &comparisons)) t.rows.push_back(toRow(p));
        how = QString("Primary index: binary search made %1 comparison(s); %2.")
                  .arg(comparisons).arg(t.rows.empty() ? "no such ID" : "record found");
    }
    ui::fillTable(m_table, t);
    m_status->setText(how);
    m_db->noteResult("Participant search", ui::s(how));
}

void ParticipantsPage::clearForm()
{
    m_id->clear();
    m_name->clear();
    m_email->clear();
    m_phone->clear();
    m_college->clear();
    m_name->setFocus();
}

void ParticipantsPage::readForm(Participant &p) const
{
    p.name = ui::s(m_name->text().trimmed());
    p.email = ui::s(m_email->text().trimmed());
    p.phone = ui::s(m_phone->text().trimmed());
    p.college = ui::s(m_college->text().trimmed());
}

void ParticipantsPage::onSelect()
{
    int r = m_table->currentRow();
    if (r < 0 || !m_table->item(r, 0)) return;
    auto cell = [&](int c) { return m_table->item(r, c) ? m_table->item(r, c)->text() : QString(); };
    m_id->setText(cell(0));
    m_name->setText(cell(1));
    m_email->setText(cell(2));
    m_phone->setText(cell(3));
    m_college->setText(cell(4));
}

// ===================================================== Registrations & Tickets
RegistrationsPage::RegistrationsPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(16);

    // ---- left: new registration ----
    auto *formBox = new QGroupBox("New Registration", this);
    formBox->setFixedWidth(340);
    auto *boxLayout = new QVBoxLayout(formBox);
    auto *form = new QFormLayout;
    form->setVerticalSpacing(8);
    m_participantId = new QSpinBox(formBox);
    m_participantId->setRange(1, 99999999);
    m_participantInfo = ui::note("", formBox);
    m_eventId = new QSpinBox(formBox);
    m_eventId->setRange(1, 99999999);
    m_eventInfo = ui::note("", formBox);
    m_type = new QComboBox(formBox);
    for (size_t i = 0; i < ticketTypes().size(); ++i) m_type->addItem(ui::q(ticketTypes()[i]));
    m_status = new QComboBox(formBox);
    for (size_t i = 0; i < registrationStatuses().size(); ++i) m_status->addItem(ui::q(registrationStatuses()[i]));
    m_amount = new QLabel("Amount: -", formBox);
    form->addRow("Participant ID", m_participantId);
    form->addRow("", m_participantInfo);
    form->addRow("Event ID", m_eventId);
    form->addRow("", m_eventInfo);
    form->addRow("Ticket type", m_type);
    form->addRow("Status", m_status);
    boxLayout->addLayout(form);
    boxLayout->addWidget(m_amount);
    QPushButton *registerBtn = ui::button("Register and issue ticket", formBox);
    boxLayout->addWidget(registerBtn);
    m_message = ui::note("Desk registration by an administrator. Amount = event ticket price x type factor (Standard 1.0, VIP 2.0, Student 0.5). "
                         "A Confirmed registration gets a ticket ID and an OFFLINE payment record; Pending has no ticket until it is paid.", formBox);
    boxLayout->addWidget(m_message);
    boxLayout->addStretch(1);

    // ---- right: tabs ----
    auto *tabs = new QTabWidget(this);
    auto *regPage = new QWidget;
    auto *regLayout = new QVBoxLayout(regPage);
    m_regTable = ui::makeTable(regPage);
    regLayout->addWidget(m_regTable, 1);
    auto *actions = new QHBoxLayout;
    QPushButton *cancelBtn = ui::button("Cancel selected", regPage, true);
    QPushButton *confirmBtn = ui::button("Mark paid (offline)", regPage, true);
    QPushButton *deleteBtn = ui::button("Delete selected", regPage, true);
    actions->addWidget(cancelBtn);
    actions->addWidget(confirmBtn);
    actions->addWidget(deleteBtn);
    actions->addStretch(1);
    regLayout->addLayout(actions);
    tabs->addTab(regPage, "Registrations");

    auto *ticketPage = new QWidget;
    auto *ticketLayout = new QVBoxLayout(ticketPage);
    m_ticketTable = ui::makeTable(ticketPage);
    ticketLayout->addWidget(m_ticketTable);
    tabs->addTab(ticketPage, "Tickets");

    root->addWidget(formBox);
    root->addWidget(tabs, 1);

    connect(m_participantId, &QSpinBox::valueChanged, this, [this](int) { updatePreview(); });
    connect(m_eventId, &QSpinBox::valueChanged, this, [this](int) { updatePreview(); });
    connect(m_type, &QComboBox::currentIndexChanged, this, [this](int) { updatePreview(); });

    connect(registerBtn, &QPushButton::clicked, this, [this]() {
        Registration r;
        std::string err;
        if (!m_db->registerParticipant(m_participantId->value(), m_eventId->value(), ui::s(m_type->currentText()),
                                       ui::s(m_status->currentText()), r, err)) {
            ui::warn(this, ui::q(err));
            return;
        }
        reload();
        m_message->setText(r.ticketId.empty()
                               ? "Registration #" + QString::number(r.id) + " saved as " + ui::q(r.status) + " (no ticket until it is paid)."
                               : "Ticket " + ui::q(r.ticketId) + " issued. Amount Rs. " + ui::q(formatRupees(r.amountPaise)) + ".");
    });
    auto selectedId = [this]() -> int {
        int r = m_regTable->currentRow();
        if (r < 0 || !m_regTable->item(r, 0)) return -1;
        return m_regTable->item(r, 0)->text().toInt();
    };
    connect(cancelBtn, &QPushButton::clicked, this, [this, selectedId]() {
        int id = selectedId();
        if (id < 0) { ui::warn(this, "Select a registration first."); return; }
        std::string err;
        if (!m_db->setRegistrationStatus(id, "Cancelled", err)) { ui::warn(this, ui::q(err)); return; }
        reload();
    });
    connect(confirmBtn, &QPushButton::clicked, this, [this, selectedId]() {
        int id = selectedId();
        if (id < 0) { ui::warn(this, "Select a registration first."); return; }
        std::string err;
        if (!m_db->setRegistrationStatus(id, "Confirmed", err)) { ui::warn(this, ui::q(err)); return; }
        reload();
    });
    connect(deleteBtn, &QPushButton::clicked, this, [this, selectedId]() {
        int id = selectedId();
        if (id < 0) { ui::warn(this, "Select a registration first."); return; }
        if (!ui::confirm(this, "Delete registration " + QString::number(id) + "?")) return;
        std::string err;
        if (!m_db->deleteRegistration(id, err)) { ui::warn(this, ui::q(err)); return; }
        reload();
    });
    updatePreview();
    reload();
}

void RegistrationsPage::refresh()
{
    updatePreview();
    reload();
}

void RegistrationsPage::updatePreview()
{
    Participant p;
    Event e;
    bool hasP = m_db->participants.get(m_participantId->value(), p);
    bool hasE = m_db->events.get(m_eventId->value(), e);
    m_participantInfo->setText(hasP ? ui::q(p.name) + " - " + ui::q(p.email) : "No participant with this ID.");
    m_eventInfo->setText(hasE ? ui::q(e.name) + " on " + ui::q(e.date) : "No event with this ID.");
    if (hasE)
        m_amount->setText("Amount: Rs. " + ui::q(formatRupees(Database::priceFor(e, ui::s(m_type->currentText())))));
    else
        m_amount->setText("Amount: -");
}

void RegistrationsPage::reload()
{
    ui::fillTable(m_regTable, m_db->table(Entity::Registrations, true));

    // Tickets tab: confirmed registrations joined with participant and event names
    std::map<int32_t, Event> events;
    std::vector<Event> evs = m_db->events.scanAll();
    for (size_t i = 0; i < evs.size(); ++i) events[evs[i].id] = evs[i];
    QList<QStringList> rows;
    std::vector<Registration> regs = m_db->registrations.inKeyOrder();
    for (size_t i = 0; i < regs.size() && rows.size() < 3000; ++i) {
        if (regs[i].status != "Confirmed") continue;
        Participant p;
        m_db->participants.get(regs[i].participantId, p);
        const Event &e = events[regs[i].eventId];
        rows << (QStringList() << ui::q(regs[i].ticketId) << ui::q(p.name) << ui::q(e.name) << ui::q(e.date)
                               << ui::q(regs[i].ticketType) << ui::q(formatRupees(regs[i].amountPaise)));
    }
    ui::fillTable(m_ticketTable,
                  QStringList() << "Ticket ID" << "Participant" << "Event" << "Event date" << "Type" << "Amount (Rs)", rows);
}
