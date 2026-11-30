// PagesInfo.cpp - Reports & File Stats, About.
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "Pages.h"
#include "UiHelpers.h"

using namespace evara;

// ================================================================== Reports
ReportsPage::ReportsPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // compact information panels
    auto *panels = new QHBoxLayout;
    panels->setSpacing(12);
    panels->addWidget(ui::indicator("Data files total size", &m_dataSize, this));
    panels->addWidget(ui::indicator("Index files total size", &m_indexSize, this));
    panels->addWidget(ui::indicator("Active records (all files)", &m_records, this));
    panels->addWidget(ui::indicator("Inserts / updates / deletes this session", &m_operations, this));
    root->addLayout(panels);

    m_files = ui::makeTable(this);
    m_files->setMaximumHeight(210);
    auto *fl = new QVBoxLayout;
    fl->addWidget(m_files);
    root->addWidget(ui::group("File statistics (read from the files on disk)", fl, this));

    m_counters = ui::makeTable(this);
    m_results = ui::makeTable(this);
    auto *cl = new QVBoxLayout;
    cl->addWidget(m_counters);
    auto *rl = new QVBoxLayout;
    rl->addWidget(m_results);
    auto *mid = new QHBoxLayout;
    mid->setSpacing(12);
    mid->addWidget(ui::group("Record operations per file (this session)", cl, this), 2);
    mid->addWidget(ui::group("Latest result of each File Structures operation", rl, this), 3);
    root->addLayout(mid, 1);

    m_report = ui::textView(this);
    m_report->setMaximumHeight(130);
    auto *bottom = new QVBoxLayout;
    auto *buttons = new QHBoxLayout;
    QPushButton *refreshBtn = ui::button("Refresh", this, true);
    QPushButton *verifyBtn = ui::button("Verify all indexes", this);
    QPushButton *compactBtn = ui::button("Compact files (remove deleted records)", this, true);
    QPushButton *integrityBtn = ui::button("Check cross-file consistency", this, true);
    buttons->addWidget(refreshBtn);
    buttons->addWidget(verifyBtn);
    buttons->addWidget(integrityBtn);
    buttons->addWidget(compactBtn);
    buttons->addStretch(1);
    bottom->addLayout(buttons);
    bottom->addWidget(m_report);
    root->addWidget(ui::group("File maintenance", bottom, this));

    connect(refreshBtn, &QPushButton::clicked, this, [this]() { refresh(); });
    connect(verifyBtn, &QPushButton::clicked, this, [this]() {
        std::vector<std::string> rep;
        bool ok = m_db->verifyAll(rep);
        QStringList lines;
        for (size_t i = 0; i < rep.size(); ++i) lines << ui::q(rep[i]);
        lines << "";
        lines << (ok ? "ALL INDEXES ARE CONSISTENT WITH THEIR DATA FILES." : "AT LEAST ONE INDEX IS INCONSISTENT.");
        m_report->setPlainText(lines.join("\n"));
        m_db->noteResult("Index verification (all files)", ok ? "consistent" : "INCONSISTENT");
        refresh();
    });
    connect(integrityBtn, &QPushButton::clicked, this, [this]() {
        std::vector<std::string> lines;
        bool ok = m_db->integrityReport(lines);
        QStringList text;
        for (size_t i = 0; i < lines.size(); ++i) text << ui::q(lines[i]);
        m_report->setPlainText(text.join("\n"));
        m_db->noteResult("Cross-file consistency", ok ? "no problem found" : "PROBLEMS FOUND");
        refresh();
    });
    connect(compactBtn, &QPushButton::clicked, this, [this]() {
        if (!ui::confirm(this, "Remove deleted records from all data files and rebuild the indexes?")) return;
        std::vector<FileStat> before = m_db->fileStats();
        std::string err;
        if (!m_db->compactAll(err)) { ui::warn(this, ui::q(err)); return; }
        std::vector<FileStat> after = m_db->fileStats();
        QStringList lines;
        for (size_t i = 0; i < before.size(); ++i)
            lines << QString("%1: %2 -> %3 (removed %4 deleted record(s))").arg(ui::q(before[i].file))
                         .arg(ui::bytesText(before[i].bytes)).arg(ui::bytesText(after[i].bytes)).arg(before[i].deleted);
        m_report->setPlainText("Compaction finished.\n" + lines.join("\n"));
        m_db->noteResult("File compaction", ui::s(lines.join("; ")));
        refresh();
    });
    refresh();
}

void ReportsPage::refresh()
{
    std::vector<FileStat> fs = m_db->fileStats();
    qint64 data = 0, idx = 0, active = 0;
    QList<QStringList> rows;
    for (size_t i = 0; i < fs.size(); ++i) {
        data += fs[i].bytes;
        idx += fs[i].indexBytes;
        active += fs[i].active;
        rows << (QStringList() << ui::q(fs[i].file) << ui::q(fs[i].kind) << ui::q(fs[i].recordSize)
                               << QString::number(fs[i].slotTotal) << QString::number(fs[i].active)
                               << QString::number(fs[i].deleted) << ui::bytesText(fs[i].bytes)
                               << ui::bytesText(fs[i].indexBytes));
    }
    ui::fillTable(m_files, QStringList() << "File" << "Record type" << "Record size" << "Slots" << "Active"
                                         << "Deleted" << "File size" << "Index size", rows);
    m_dataSize->setText(ui::bytesText(data));
    m_indexSize->setText(ui::bytesText(idx));
    m_records->setText(QString::number(active));
    m_operations->setText(QString("%1 / %2 / %3").arg(m_db->totalInserts()).arg(m_db->totalUpdates()).arg(m_db->totalDeletes()));

    QList<QStringList> c;
    auto add = [&c](const QString &name, const OpCounts &o) {
        c << (QStringList() << name << QString::number(o.inserts) << QString::number(o.updates)
                            << QString::number(o.deletes) << QString::number(o.reads));
    };
    add("events.dat", m_db->events.ops);
    add("participants.dat", m_db->participants.ops);
    add("registrations.dat", m_db->registrations.ops);
    add("eventinfo.dat", m_db->eventInfo.ops);
    add("payments.dat", m_db->payments.ops);
    ui::fillTable(m_counters, QStringList() << "File" << "Inserts" << "Updates" << "Deletes" << "Record reads", c);

    QList<QStringList> r;
    const std::vector<std::pair<std::string, std::string>> &res = m_db->results();
    for (size_t i = 0; i < res.size(); ++i) r << (QStringList() << ui::q(res[i].first) << ui::q(res[i].second));
    if (r.isEmpty()) r << (QStringList() << "(nothing run yet)" << "Run searches, sorts, merges and index operations; their results appear here.");
    ui::fillTable(m_results, QStringList() << "Operation" << "Latest result", r);
}

// =================================================================== About
AboutPage::AboutPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    auto *left = new QVBoxLayout;
    auto *text = new QLabel(this);
    text->setTextFormat(Qt::RichText);
    text->setWordWrap(true);
    text->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    text->setText(
        "<p><b>EVARA - Event Registration and Ticket Management System</b></p>"
        "<p>Subject: File Structures<br>Subject code: UE25IS3505<br>"
        "Department: Information Science and Engineering<br>Semester: 5th<br>"
        "University: GM University, Davanagere, Karnataka</p>"
        "<p>EVARA has two programs that share the same binary files: the <b>Student Portal</b> (discover events, register, "
        "simulated payment, ticket) and this <b>Admin Portal</b> (login required). No database is used. The project shows, on "
        "one realistic data set, how file organisation, indexing, searching, sorting, buffering, matching and merging work.</p>"
        "<p><b>Record layouts</b><br>events.dat: fixed, 128 bytes<br>registrations.dat: fixed, 64 bytes<br>"
        "payments.dat: fixed, 80 bytes<br>participants.dat: variable, length-prefixed<br>"
        "eventinfo.dat: variable (category, description)</p>"
        "<p><b>Data folder</b><br>" + ui::q(m_db->dataDir()).toHtmlEscaped() + "</p>"
        "<p>Technology: C++17, Qt 6 Widgets, CMake.</p>");
    left->addWidget(text);
    left->addStretch(1);
    auto *leftBox = ui::group("Project", left, this);
    leftBox->setFixedWidth(380);

    struct Row { const char *concept, *where, *page; };
    static const Row rows[] = {
        {"Binary file creation", "RecordFileBase::create / open (RecordFiles.cpp)", "Dashboard - Data Files"},
        {"Sequential access", "FixedRecordFile::next, RecordStore::scanAll", "File Access - Sequential"},
        {"Direct (random) access", "FixedRecordFile::offsetOfRrn + read", "File Access - Direct"},
        {"Indexed sequential access", "Database::indexedSequential (PrimaryIndex::lowerBound)", "File Access - Indexed"},
        {"Insert / update / delete / retrieve", "RecordStore::add, update, remove, get", "Events, Participants, Registrations"},
        {"Record validation", "EventTraits / ParticipantTraits / RegistrationTraits::validate", "All forms"},
        {"Fixed-length records", "EventTraits, RegistrationTraits, PaymentTraits, FixedRecordFile", "events.dat, registrations.dat, payments.dat"},
        {"Variable-length records", "ParticipantTraits, EventInfoTraits, VarRecordFile", "participants.dat, eventinfo.dat"},
        {"Buffer management", "processRegistrationsBuffered, FixedRecordFile::readBlock", "Buffer Processing"},
        {"Primary index", "PrimaryIndex (Indexes.cpp)", "Index Management"},
        {"Secondary index", "SecondaryIndex", "Participants search, Student category filter, Index Management"},
        {"Multilevel index", "MultiLevelIndex", "Index Management"},
        {"B-Tree", "BTree (Trees.cpp)", "Index Management"},
        {"B+ Tree", "BPlusTree (Trees.cpp)", "Index Management"},
        {"Index maintenance and consistency", "RecordStore (all changes), stale-index check on load, verifyIndexes", "Index Management, Reports"},
        {"Linear and binary search", "linearSearch, binarySearch (Algorithms.cpp)", "Search"},
        {"Heap Sort", "heapSort template, heapSortTable", "Sorting & Heap Sort, Student event list order"},
        {"File matching", "matchTables (co-sequential match)", "File Matching & Merging"},
        {"Multi-way merge", "externalSortRegistrations (runs + k-way min-heap merge)", "File Matching & Merging"},
        {"Reports and file statistics", "Database::fileStats, noteResult", "Reports & File Stats"},
        {"Several programs, one set of files", "Database::WriteGuard (FileLock), RecordStore::syncIfChanged", "Student + Admin open together"},
        {"Admin authorization", "Auth (PBKDF2 password hash), Database::elevate / requireAdmin", "Admin login, every privileged call"},
    };
    QList<QStringList> list;
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i)
        list << (QStringList() << rows[i].concept << rows[i].where << rows[i].page);
    QTableWidget *table = ui::makeTable(this);
    ui::fillTable(table, QStringList() << "File Structures concept" << "Implemented in (C++)" << "Where to see it", list);
    auto *tl = new QVBoxLayout;
    tl->addWidget(table);

    root->addWidget(leftBox);
    root->addWidget(ui::group("Where each concept is implemented", tl, this), 1);
}
