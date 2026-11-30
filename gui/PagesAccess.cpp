// PagesAccess.cpp - File Access, Search, Sorting & Heap Sort.
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include "Pages.h"
#include "UiHelpers.h"

using namespace evara;

// ============================================================== File Access
FileAccessPage::FileAccessPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // ---- top: choose the file, then the access method ----
    auto *fileRow = new QHBoxLayout;
    m_entity = ui::entityCombo(this);
    fileRow->addWidget(new QLabel("File to access:", this));
    fileRow->addWidget(m_entity);
    fileRow->addStretch(1);
    root->addWidget(ui::group("1. Choose the file", fileRow, this));

    auto *tabs = new QTabWidget(this);

    // tab: sequential
    auto *seq = new QWidget;
    auto *seqLayout = new QHBoxLayout(seq);
    m_rows = new QSpinBox(seq);
    m_rows->setRange(1, 5000);
    m_rows->setValue(20);
    QPushButton *seqBtn = ui::button("Read file sequentially", seq);
    seqLayout->addWidget(new QLabel("Show first", seq));
    seqLayout->addWidget(m_rows);
    seqLayout->addWidget(new QLabel("records", seq));
    seqLayout->addWidget(seqBtn);
    seqLayout->addStretch(1);
    tabs->addTab(seq, "Sequential access");

    // tab: direct
    auto *dir = new QWidget;
    auto *dirLayout = new QHBoxLayout(dir);
    m_rrn = new QSpinBox(dir);
    m_rrn->setRange(0, 100000000);
    QPushButton *rrnBtn = ui::button("Read by record number", dir);
    m_id = new QSpinBox(dir);
    m_id->setRange(1, 99999999);
    QPushButton *idBtn = ui::button("Read by ID (primary index)", dir);
    dirLayout->addWidget(new QLabel("Record number (RRN, starts at 0):", dir));
    dirLayout->addWidget(m_rrn);
    dirLayout->addWidget(rrnBtn);
    dirLayout->addSpacing(20);
    dirLayout->addWidget(new QLabel("or record ID:", dir));
    dirLayout->addWidget(m_id);
    dirLayout->addWidget(idBtn);
    dirLayout->addStretch(1);
    tabs->addTab(dir, "Direct (random) access");

    // tab: indexed sequential
    auto *isq = new QWidget;
    auto *isqLayout = new QHBoxLayout(isq);
    m_startKey = new QSpinBox(isq);
    m_startKey->setRange(1, 99999999);
    m_count = new QSpinBox(isq);
    m_count->setRange(1, 500);
    m_count->setValue(10);
    QPushButton *isqBtn = ui::button("Read through the index", isq);
    isqLayout->addWidget(new QLabel("Start at key:", isq));
    isqLayout->addWidget(m_startKey);
    isqLayout->addWidget(new QLabel("Number of records:", isq));
    isqLayout->addWidget(m_count);
    isqLayout->addWidget(isqBtn);
    isqLayout->addStretch(1);
    tabs->addTab(isq, "Indexed sequential access");

    auto *tabLayout = new QVBoxLayout;
    tabLayout->addWidget(tabs);
    root->addWidget(ui::group("2. Choose the access method", tabLayout, this));

    // ---- bottom: result table + explanation ----
    m_table = ui::makeTable(this);
    m_details = ui::textView(this);
    auto *left = new QVBoxLayout;
    left->addWidget(m_table);
    auto *right = new QVBoxLayout;
    right->addWidget(m_details);
    auto *results = new QHBoxLayout;
    results->setSpacing(14);
    results->addWidget(ui::group("Selected record(s)", left, this), 3);
    results->addWidget(ui::group("Access method used and I/O details", right, this), 2);
    root->addLayout(results, 1);

    connect(seqBtn, &QPushButton::clicked, this, [this]() {
        show(m_db->sequentialAccess(entity(), static_cast<size_t>(m_rows->value())), "Sequential access");
    });
    connect(rrnBtn, &QPushButton::clicked, this, [this]() {
        show(m_db->directByRrn(entity(), m_rrn->value()), "Direct access (RRN)");
    });
    connect(idBtn, &QPushButton::clicked, this, [this]() {
        show(m_db->directById(entity(), m_id->value()), "Direct access (primary index)");
    });
    connect(isqBtn, &QPushButton::clicked, this, [this]() {
        show(m_db->indexedSequential(entity(), m_startKey->value(), static_cast<size_t>(m_count->value())),
             "Indexed sequential access");
    });
    m_table->setColumnCount(0);
    m_details->setPlainText("Choose a file and an access method, then press the button.\n\n"
                            "Sequential : read from the first record to the last.\n"
                            "Direct     : jump straight to a record (by record number, or by ID through the index).\n"
                            "Indexed sequential: use the index to find a start key, then read in key order.");
}

Entity FileAccessPage::entity() const { return static_cast<Entity>(m_entity->currentIndex()); }

void FileAccessPage::show(const AccessResult &r, const QString &method)
{
    ui::fillTable(m_table, r.table);
    QStringList lines;
    lines << (r.ok ? "RESULT: success" : "RESULT: " + ui::q(r.message));
    lines << "";
    for (size_t i = 0; i < r.details.size(); ++i) lines << ui::q(r.details[i]);
    m_details->setPlainText(lines.join("\n"));
    QString summary = r.ok ? QString::number(r.table.rows.size()) + " record(s) returned from " + ui::q(entityFileName(entity()))
                           : ui::q(r.message);
    m_db->noteResult("File access: " + ui::s(method), ui::s(summary));
    m_db->log(ui::s(method) + " on " + entityFileName(entity()));
}

// ================================================================== Search
SearchPage::SearchPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // ---- top: criteria ----
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(10);
    m_entity = ui::entityCombo(this);
    m_field = new QComboBox(this);
    m_key = new QLineEdit(this);
    m_key->setPlaceholderText("Value to look for (exact match)");
    m_method = new QComboBox(this);
    m_method->addItems(QStringList() << "Linear search" << "Binary search");
    QPushButton *go = ui::button("Search", this);
    grid->addWidget(new QLabel("File", this), 0, 0);
    grid->addWidget(new QLabel("Field", this), 0, 1);
    grid->addWidget(new QLabel("Search key", this), 0, 2);
    grid->addWidget(new QLabel("Method", this), 0, 3);
    grid->addWidget(m_entity, 1, 0);
    grid->addWidget(m_field, 1, 1);
    grid->addWidget(m_key, 1, 2);
    grid->addWidget(m_method, 1, 3);
    grid->addWidget(go, 1, 4);
    grid->setColumnStretch(2, 1);
    root->addWidget(ui::group("Search criteria", grid, this));

    // ---- bottom: results table + report ----
    m_table = ui::makeTable(this);
    m_report = ui::textView(this);
    auto *left = new QVBoxLayout;
    left->addWidget(m_table);
    auto *right = new QVBoxLayout;
    right->addWidget(m_report);
    auto *results = new QHBoxLayout;
    results->setSpacing(14);
    results->addWidget(ui::group("Matching records", left, this), 3);
    results->addWidget(ui::group("Search report", right, this), 2);
    root->addLayout(results, 1);

    fillFields();
    connect(m_entity, &QComboBox::currentIndexChanged, this, [this](int) { fillFields(); });
    connect(go, &QPushButton::clicked, this, [this]() { run(); });
    connect(m_key, &QLineEdit::returnPressed, this, [this]() { run(); });
    m_report->setPlainText("Linear search : compares the key with every record, one after another.\n"
                           "Binary search : needs data sorted by the search field. EVARA first sorts a copy with Heap Sort,\n"
                           "                then repeatedly halves the range.\n\n"
                           "Use secondary fields such as Name, Venue, Email or Status, or the ID.");
}

void SearchPage::fillFields()
{
    m_field->clear();
    Table t = emptyTable(static_cast<Entity>(m_entity->currentIndex()));
    for (size_t i = 0; i < t.cols.size(); ++i) m_field->addItem(ui::q(t.cols[i].name));
}

void SearchPage::run()
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    int col = m_field->currentIndex();
    QString key = m_key->text().trimmed();
    if (key.isEmpty() || col < 0) { ui::warn(this, "Enter a search key."); return; }
    Table data = m_db->table(e, false);                  // file order
    if (data.cols[static_cast<size_t>(col)].numeric) {
        bool ok = false;
        key.toDouble(&ok);
        if (!ok) { ui::warn(this, "This field is numeric. Enter a number."); return; }
    }

    QStringList lines;
    SearchStats st;
    if (m_method->currentIndex() == 0) {
        st = linearSearch(data, col, ui::s(key));
    } else {
        SortStats ss;
        heapSortTable(data, col, true, ss);
        lines << QString("Step 1: Heap Sort on '%1' (%2 comparisons, %3 swaps) so that binary search is allowed.")
                     .arg(ui::q(data.cols[static_cast<size_t>(col)].name)).arg(ss.comparisons).arg(ss.swaps);
        st = binarySearch(data, col, ui::s(key));
    }
    Table found = emptyTable(e);
    for (size_t i = 0; i < st.hits.size(); ++i) found.rows.push_back(data.rows[st.hits[i]]);
    ui::fillTable(m_table, found);

    lines << QString("Method          : %1").arg(ui::q(st.method));
    lines << QString("File / field    : %1 / %2").arg(ui::q(entityFileName(e))).arg(ui::q(data.cols[static_cast<size_t>(col)].name));
    lines << QString("Search key      : %1").arg(key);
    lines << QString("Records searched: %1").arg(data.rows.size());
    lines << QString("Comparisons     : %1").arg(st.comparisons);
    lines << QString("Result          : %1").arg(st.found ? QString::number(st.hits.size()) + " record(s) found" : "not found");
    lines << "";
    lines << ui::q(st.note);
    m_report->setPlainText(lines.join("\n"));

    QString summary = QString("%1 for '%2' in %3: %4, %5 comparisons")
                          .arg(ui::q(st.method)).arg(key).arg(ui::q(entityFileName(e)))
                          .arg(st.found ? "found" : "not found").arg(st.comparisons);
    m_db->noteResult("Search", ui::s(summary));
    m_db->log(ui::s(summary));
}

// =========================================================== Sorting & Heap Sort
SortingPage::SortingPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---- left: options ----
    auto *options = new QGroupBox("Sorting options", this);
    options->setFixedWidth(300);
    auto *optLayout = new QVBoxLayout(options);
    m_entity = ui::entityCombo(options);
    m_field = new QComboBox(options);
    m_order = new QComboBox(options);
    m_order->addItems(QStringList() << "Ascending" << "Descending");
    QPushButton *go = ui::button("Sort with Heap Sort", options);
    optLayout->addWidget(new QLabel("File", options));
    optLayout->addWidget(m_entity);
    optLayout->addWidget(new QLabel("Sort by field", options));
    optLayout->addWidget(m_field);
    optLayout->addWidget(new QLabel("Order", options));
    optLayout->addWidget(m_order);
    optLayout->addSpacing(6);
    optLayout->addWidget(go);
    m_stats = ui::textView(options);
    optLayout->addWidget(m_stats, 1);

    // ---- right: original and sorted side by side ----
    m_original = ui::makeTable(this);
    m_sorted = ui::makeTable(this);
    auto *l1 = new QVBoxLayout;
    l1->addWidget(m_original);
    auto *l2 = new QVBoxLayout;
    l2->addWidget(m_sorted);
    auto *tables = new QHBoxLayout;
    tables->setSpacing(12);
    tables->addWidget(ui::group("Original order (as stored in the file)", l1, this), 1);
    tables->addWidget(ui::group("Sorted result", l2, this), 1);

    root->addWidget(options);
    root->addLayout(tables, 1);

    fillFields();
    connect(m_entity, &QComboBox::currentIndexChanged, this, [this](int) { fillFields(); });
    connect(go, &QPushButton::clicked, this, [this]() { run(); });
    m_stats->setPlainText("Heap Sort\n"
                          "1. Build a max-heap from the records.\n"
                          "2. Swap the largest record with the last one,\n"
                          "   shrink the heap and repair it.\n"
                          "3. Repeat until the heap is empty.\n\n"
                          "Time: O(n log n) in every case.\n"
                          "Extra memory: none (in place).");
}

void SortingPage::fillFields()
{
    m_field->clear();
    Table t = emptyTable(static_cast<Entity>(m_entity->currentIndex()));
    for (size_t i = 0; i < t.cols.size(); ++i) m_field->addItem(ui::q(t.cols[i].name));
}

void SortingPage::run()
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    int col = m_field->currentIndex();
    if (col < 0) return;
    bool asc = m_order->currentIndex() == 0;
    Table original = m_db->table(e, false);
    Table sorted = original;
    SortStats st;
    heapSortTable(sorted, col, asc, st);
    ui::fillTable(m_original, original);
    ui::fillTable(m_sorted, sorted);

    QStringList lines;
    lines << "Heap Sort finished";
    lines << QString("File       : %1").arg(ui::q(entityFileName(e)));
    lines << QString("Sorted by  : %1 (%2)").arg(ui::q(original.cols[static_cast<size_t>(col)].name)).arg(asc ? "ascending" : "descending");
    lines << QString("Records    : %1").arg(st.records);
    lines << QString("Comparisons: %1").arg(st.comparisons);
    lines << QString("Swaps      : %1").arg(st.swaps);
    lines << QString("Checked in order: %1").arg(st.verified ? "yes" : "NO");
    if (original.rows.size() > 3000) lines << "Tables show the first 3000 rows only; all rows were sorted.";
    m_stats->setPlainText(lines.join("\n"));

    QString summary = QString("Heap Sort of %1 by %2: %3 records, %4 comparisons, %5 swaps, verified %6")
                          .arg(ui::q(entityFileName(e))).arg(ui::q(original.cols[static_cast<size_t>(col)].name))
                          .arg(st.records).arg(st.comparisons).arg(st.swaps).arg(st.verified ? "yes" : "no");
    m_db->noteResult("Heap Sort", ui::s(summary));
    m_db->log(ui::s(summary));
}
