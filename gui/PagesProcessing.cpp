// PagesProcessing.cpp - Buffer Processing, File Matching & Merging, Index Management.
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <cstdio>

#include "Pages.h"
#include "UiHelpers.h"

using namespace evara;

// ======================================================== Buffer Processing
BufferPage::BufferPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---- left: configuration ----
    auto *config = new QGroupBox("Buffer configuration", this);
    config->setFixedWidth(300);
    auto *cfgLayout = new QVBoxLayout(config);
    m_fileInfo = ui::note("", config);
    cfgLayout->addWidget(m_fileInfo);
    cfgLayout->addWidget(new QLabel("Buffer size (records per read request)", config));
    m_bufferSize = new QSpinBox(config);
    m_bufferSize->setRange(1, 4096);
    m_bufferSize->setValue(64);
    cfgLayout->addWidget(m_bufferSize);
    QPushButton *withBuf = ui::button("Process WITH buffer", config);
    QPushButton *noBuf = ui::button("Process WITHOUT buffer (1 record per read)", config, true);
    cfgLayout->addWidget(withBuf);
    cfgLayout->addWidget(noBuf);
    cfgLayout->addSpacing(10);
    cfgLayout->addWidget(new QLabel("Create extra test registrations", config));
    m_generateCount = new QSpinBox(config);
    m_generateCount->setRange(100, 100000);
    m_generateCount->setSingleStep(1000);
    m_generateCount->setValue(5000);
    cfgLayout->addWidget(m_generateCount);
    QPushButton *gen = ui::button("Generate registrations", config, true);
    cfgLayout->addWidget(gen);
    cfgLayout->addWidget(ui::note("Task performed on every record: add up the amounts of Confirmed registrations. "
                                  "The result must be the same with and without a buffer; only the number of read requests changes.", config));
    cfgLayout->addStretch(1);

    // ---- right: slots, history, status ----
    auto *right = new QVBoxLayout;
    right->setSpacing(10);

    auto *slotLayout = new QVBoxLayout;
    auto *slotRow = new QHBoxLayout;
    slotRow->setSpacing(6);
    for (int i = 0; i < 16; ++i) {
        auto *l = new QLabel("-", this);
        l->setObjectName("slotEmpty");
        l->setAlignment(Qt::AlignCenter);
        m_slots.push_back(l);
        slotRow->addWidget(l);
    }
    slotRow->addStretch(1);
    m_slotCaption = ui::note("Run the processing to see the buffer filled with record IDs.", this);
    slotLayout->addLayout(slotRow);
    slotLayout->addWidget(m_slotCaption);
    right->addWidget(ui::group("Buffer slots (first batch; one slot = one record)", slotLayout, this));

    m_history = ui::makeTable(this);
    auto *histLayout = new QVBoxLayout;
    histLayout->addWidget(m_history);
    right->addWidget(ui::group("Runs on registrations.dat", histLayout, this), 1);

    m_status = ui::textView(this);
    m_status->setMaximumHeight(170);
    auto *statLayout = new QVBoxLayout;
    statLayout->addWidget(m_status);
    right->addWidget(ui::group("Current buffer contents and processing status", statLayout, this));

    root->addWidget(config);
    root->addLayout(right, 1);

    connect(withBuf, &QPushButton::clicked, this, [this]() { run(true); });
    connect(noBuf, &QPushButton::clicked, this, [this]() { run(false); });
    connect(gen, &QPushButton::clicked, this, [this]() {
        size_t made = m_db->generateRegistrations(static_cast<size_t>(m_generateCount->value()));
        m_db->log("Generated " + std::to_string(made) + " test registrations");
        updateFileInfo();
        ui::info(this, QString("%1 registrations were added to registrations.dat.").arg(made));
    });
    ui::fillTable(m_history, QStringList() << "Mode" << "Buffer size" << "Records" << "Read requests"
                                           << "Records per request" << "Time (ms)" << "Confirmed total (Rs)",
                  QList<QStringList>());
    m_status->setPlainText("Without a buffer the program sends one read request to the file for every record.\n"
                           "With a buffer, one request reads many consecutive records into memory and the program\n"
                           "then processes them from memory, so far fewer requests reach the file.");
    updateFileInfo();
}

void BufferPage::updateFileInfo()
{
    FixedRecordFile &f = m_db->registrations.file();
    m_fileInfo->setText(QString("registrations.dat: %1 record slots, %2 on disk.")
                            .arg(f.slotCount()).arg(ui::bytesText(f.fileSize())));
}

void BufferPage::run(bool buffered)
{
    size_t size = buffered ? static_cast<size_t>(m_bufferSize->value()) : 1;
    BufferRun r;
    std::string err;
    if (!processRegistrationsBuffered(m_db->registrations.file(), size, r, err)) {
        ui::warn(this, ui::q(err));
        return;
    }
    // slots
    size_t visible = size < 16 ? size : 16;
    for (size_t i = 0; i < m_slots.size(); ++i) {
        QLabel *l = m_slots[i];
        l->setVisible(i < visible);
        if (i < r.firstBatchIds.size()) {
            l->setText("#" + QString::number(r.firstBatchIds[i]));
            l->setObjectName("slot");
        } else {
            l->setText("empty");
            l->setObjectName("slotEmpty");
        }
        l->style()->unpolish(l);          // apply the changed object name to the style sheet
        l->style()->polish(l);
    }
    m_slotCaption->setText(QString("Buffer capacity: %1 record(s) per read request%2")
                               .arg(size).arg(size > 16 ? " (only the first 16 slots are drawn)." : "."));

    // history
    QString totalText = QString::number(r.confirmedPaise / 100) + "." + QString("%1").arg(r.confirmedPaise % 100, 2, 10, QChar('0'));
    double perRequest = r.readCalls ? static_cast<double>(r.records) / static_cast<double>(r.readCalls) : 0.0;
    m_historyRows << (QStringList() << (buffered ? "With buffer" : "No buffer") << QString::number(size)
                                    << QString::number(r.records) << QString::number(r.readCalls)
                                    << QString::number(perRequest, 'f', 1) << QString::number(r.millis, 'f', 2) << totalText);
    while (m_historyRows.size() > 30) m_historyRows.removeFirst();
    ui::fillTable(m_history, QStringList() << "Mode" << "Buffer size" << "Records" << "Read requests"
                                           << "Records per request" << "Time (ms)" << "Confirmed total (Rs)",
                  m_historyRows);

    // status
    QStringList lines;
    lines << QString("Mode: %1, buffer size %2").arg(buffered ? "buffered" : "unbuffered").arg(size);
    lines << QString("Records processed : %1").arg(r.records);
    lines << QString("Batches (read requests): %1").arg(r.batches);
    QString sizes;
    for (size_t i = 0; i < r.batchRecords.size() && i < 10; ++i) sizes += (i ? ", " : "") + QString::number(r.batchRecords[i]);
    lines << QString("Records per batch (first 10): %1").arg(sizes);
    lines << QString("Confirmed registrations: %1, total amount Rs. %2").arg(r.confirmedCount).arg(totalText);
    lines << QString("Time measured on this computer: %1 ms (the operating system may cache the file)").arg(r.millis, 0, 'f', 2);
    if (!buffered) {
        m_lastUnbuffered = r;
        m_haveUnbuffered = true;
    } else if (m_haveUnbuffered && m_lastUnbuffered.records == r.records && m_lastUnbuffered.readCalls > 0) {
        double saved = 100.0 * (1.0 - static_cast<double>(r.readCalls) / static_cast<double>(m_lastUnbuffered.readCalls));
        lines << QString("Compared with the last unbuffered run: read requests %1 -> %2 (%3% fewer).")
                     .arg(m_lastUnbuffered.readCalls).arg(r.readCalls).arg(saved, 0, 'f', 1);
        lines << (m_lastUnbuffered.confirmedPaise == r.confirmedPaise ? "Both runs produced the same total: correct."
                                                                       : "WARNING: totals differ!");
    }
    m_status->setPlainText(lines.join("\n"));

    QString summary = QString("%1 (size %2): %3 records, %4 read requests, %5 ms")
                          .arg(buffered ? "Buffered" : "Unbuffered").arg(size).arg(r.records).arg(r.readCalls).arg(r.millis, 0, 'f', 2);
    m_db->noteResult(buffered ? "Buffer processing (buffered)" : "Buffer processing (unbuffered)", ui::s(summary));
    m_db->log(ui::s(summary));
}

// =================================================== File Matching & Merging
MatchMergePage::MatchMergePage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    auto *tabs = new QTabWidget(this);
    root->addWidget(tabs);

    // ============ tab 1: matching ============
    auto *matchPage = new QWidget;
    auto *ml = new QVBoxLayout(matchPage);
    ml->setSpacing(10);
    auto *bar = new QHBoxLayout;
    m_matchType = new QComboBox(matchPage);
    m_matchType->addItems(QStringList() << "events.dat  <->  registrations.dat   (key: event ID)"
                                        << "participants.dat  <->  registrations.dat   (key: participant ID)");
    QPushButton *matchBtn = ui::button("Run file matching", matchPage);
    bar->addWidget(new QLabel("Files to match:", matchPage));
    bar->addWidget(m_matchType, 1);
    bar->addWidget(matchBtn);
    ml->addLayout(bar);

    m_left = ui::makeTable(matchPage);
    m_right = ui::makeTable(matchPage);
    auto *l1 = new QVBoxLayout;
    l1->addWidget(m_left);
    auto *l2 = new QVBoxLayout;
    l2->addWidget(m_right);
    m_leftBox = ui::group("Input file 1", l1, matchPage);
    m_rightBox = ui::group("Input file 2", l2, matchPage);
    auto *inputs = new QHBoxLayout;
    inputs->setSpacing(12);
    inputs->addWidget(m_leftBox, 1);
    inputs->addWidget(m_rightBox, 1);
    ml->addLayout(inputs, 1);

    m_out = ui::makeTable(matchPage);
    m_matchSummary = ui::note("Press 'Run file matching'. Both inputs are sorted by the key with Heap Sort, then compared "
                              "in one pass (co-sequential match).", matchPage);
    auto *l3 = new QVBoxLayout;
    l3->addWidget(m_out);
    l3->addWidget(m_matchSummary);
    ml->addWidget(ui::group("Matched output", l3, matchPage), 1);
    tabs->addTab(matchPage, "File matching");

    // ============ tab 2: multi-way merge ============
    auto *mergePage = new QWidget;
    auto *gl = new QVBoxLayout(mergePage);
    gl->setSpacing(10);
    auto *mbar = new QHBoxLayout;
    m_runCount = new QSpinBox(mergePage);
    m_runCount->setRange(2, 8);
    m_runCount->setValue(4);
    QPushButton *mergeBtn = ui::button("Create sorted runs and merge", mergePage);
    mbar->addWidget(new QLabel("Number of runs (k):", mergePage));
    mbar->addWidget(m_runCount);
    mbar->addWidget(mergeBtn);
    mbar->addStretch(1);
    gl->addLayout(mbar);

    m_runs = ui::makeTable(mergePage);
    m_mergeStats = ui::textView(mergePage);
    auto *r1 = new QVBoxLayout;
    r1->addWidget(m_runs);
    auto *r2 = new QVBoxLayout;
    r2->addWidget(m_mergeStats);
    auto *top = new QHBoxLayout;
    top->setSpacing(12);
    top->addWidget(ui::group("Input files: sorted runs", r1, mergePage), 3);
    top->addWidget(ui::group("Merge statistics", r2, mergePage), 2);
    gl->addLayout(top, 1);

    m_merged = ui::makeTable(mergePage);
    auto *r3 = new QVBoxLayout;
    r3->addWidget(m_merged);
    gl->addWidget(ui::group("Merged output (registrations_sorted.dat, first 300 records, sorted by event ID then registration ID)", r3, mergePage), 2);
    tabs->addTab(mergePage, "Multi-way merge");

    connect(matchBtn, &QPushButton::clicked, this, [this]() { runMatch(); });
    connect(mergeBtn, &QPushButton::clicked, this, [this]() { runMerge(); });
    m_mergeStats->setPlainText("External sort + k-way merge\n\n"
                               "1. Registrations are split into k runs.\n"
                               "2. Each run is sorted in memory with Heap Sort\n"
                               "   and written to its own run file.\n"
                               "3. A min-heap holding one record from every run\n"
                               "   repeatedly outputs the smallest record,\n"
                               "   producing one sorted output file.");
}

void MatchMergePage::runMatch()
{
    bool events = m_matchType->currentIndex() == 0;
    Table left = m_db->table(events ? Entity::Events : Entity::Participants, true);
    Table right = m_db->table(Entity::Registrations, true);
    MatchResult m = events ? matchTables(left, 0, "Event.", right, 2, "Reg.")
                           : matchTables(left, 0, "Person.", right, 1, "Reg.");
    ui::fillTable(m_left, left);
    ui::fillTable(m_right, right);
    ui::fillTable(m_out, m.output);
    m_leftBox->setTitle(QString("Input file 1: %1 (%2 records)").arg(events ? "events.dat" : "participants.dat").arg(m.leftCount));
    m_rightBox->setTitle(QString("Input file 2: registrations.dat (%1 records)").arg(m.rightCount));
    QString text = QString("Matched pairs: %1   |   %2 without registrations: %3   |   registrations without a %4: %5   |   "
                           "merge comparisons: %6   |   heap-sort comparisons: %7")
                       .arg(m.matched).arg(events ? "events" : "participants").arg(m.leftUnmatched)
                       .arg(events ? "event" : "participant").arg(m.rightUnmatched).arg(m.comparisons)
                       .arg(m.leftSort.comparisons + m.rightSort.comparisons);
    if (m.output.rows.size() > 3000) text += "   |   table shows the first 3000 pairs";
    m_matchSummary->setText(text);
    m_db->noteResult("File matching", ui::s(QString("%1 matched pairs, %2 left unmatched, %3 right unmatched")
                                                .arg(m.matched).arg(m.leftUnmatched).arg(m.rightUnmatched)));
    m_db->log(ui::s(QString("File matching run: %1 matched pairs").arg(m.matched)));
}

void MatchMergePage::runMerge()
{
    MergeStats ms;
    std::string err;
    if (!externalSortRegistrations(m_db->registrations.file(), static_cast<size_t>(m_runCount->value()),
                                   m_db->dataDir() + "/tmp", ms, err)) {
        ui::warn(this, ui::q(err));
        return;
    }
    QList<QStringList> rows;
    for (size_t i = 0; i < ms.runs; ++i)
        rows << (QStringList() << "run_" + QString::number(i + 1) + ".dat" << QString::number(ms.runSizes[i])
                               << ui::q(ms.runFirstKey[i]) << ui::q(ms.runLastKey[i]));
    ui::fillTable(m_runs, QStringList() << "Run file" << "Records" << "First key (event/reg)" << "Last key (event/reg)", rows);

    Table out = emptyTable(Entity::Registrations);
    std::vector<Registration> preview = readRawRegistrations(ms.outputPath, 300);
    for (size_t i = 0; i < preview.size(); ++i) out.rows.push_back(toRow(preview[i]));
    ui::fillTable(m_merged, out);

    QStringList lines;
    lines << "Merge finished";
    lines << QString("Input records     : %1").arg(ms.totalRecords);
    lines << QString("Runs (k)          : %1").arg(ms.runs);
    lines << QString("Heap-sort compares: %1 (sorting the runs)").arg(ms.sortComparisons);
    lines << QString("Merge comparisons : %1 (min-heap)").arg(ms.mergeComparisons);
    lines << QString("Output records    : %1").arg(ms.outputRecords);
    lines << QString("Record count kept : %1").arg(ms.countOk ? "yes" : "NO");
    lines << QString("Output in order   : %1").arg(ms.sortedOk ? "yes (checked by reading the output file back)" : "NO");
    lines << QString("Output file       : %1").arg(ui::q(ms.outputPath));
    m_mergeStats->setPlainText(lines.join("\n"));

    QString summary = QString("%1-way merge: %2 records in %3 runs, %4 merge comparisons, output sorted: %5")
                          .arg(ms.runs).arg(ms.totalRecords).arg(ms.runs).arg(ms.mergeComparisons).arg(ms.sortedOk ? "yes" : "no");
    m_db->noteResult("Multi-way merge", ui::s(summary));
    m_db->log(ui::s(summary));
}

// ========================================================== Index Management
namespace {
const std::vector<IndexEntry> &primaryOf(Database *db, Entity e)
{
    if (e == Entity::Events) return db->events.primary().entries();
    if (e == Entity::Participants) return db->participants.primary().entries();
    return db->registrations.primary().entries();
}
const std::vector<SecondaryEntry> &secondaryOf(Database *db, Entity e)
{
    if (e == Entity::Events) return db->events.secondary().entries();
    if (e == Entity::Participants) return db->participants.secondary().entries();
    return db->registrations.secondary().entries();
}
} // namespace

IndexPage::IndexPage(Database *db, QWidget *parent) : PageBase(db, parent)
{
    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(14);

    // ---- left: controls ----
    auto *controls = new QGroupBox("Index selection", this);
    controls->setFixedWidth(300);
    auto *cl = new QVBoxLayout(controls);
    m_entity = ui::entityCombo(controls);
    m_type = new QComboBox(controls);
    m_type->addItems(QStringList() << "Primary index (sorted by ID)" << "Secondary index (name / key)"
                                   << "Multilevel index" << "B-Tree" << "B+ Tree");
    m_paramLabel = new QLabel("Block size", controls);
    m_param = new QSpinBox(controls);
    m_param->setRange(2, 16);
    m_param->setValue(4);
    cl->addWidget(new QLabel("File", controls));
    cl->addWidget(m_entity);
    cl->addWidget(new QLabel("Index type", controls));
    cl->addWidget(m_type);
    cl->addWidget(m_paramLabel);
    cl->addWidget(m_param);
    QPushButton *showBtn = ui::button("Show index", controls);
    cl->addWidget(showBtn);
    cl->addSpacing(8);
    cl->addWidget(new QLabel("Key (number, or text for the secondary index)", controls));
    m_key = new QLineEdit(controls);
    cl->addWidget(m_key);
    QPushButton *searchBtn = ui::button("Search key", controls);
    QPushButton *insertBtn = ui::button("Insert key (B-Tree / B+ Tree demo)", controls, true);
    cl->addWidget(searchBtn);
    cl->addWidget(insertBtn);
    cl->addSpacing(8);
    QPushButton *verifyBtn = ui::button("Verify index against data file", controls, true);
    QPushButton *rebuildBtn = ui::button("Rebuild index files from data file", controls, true);
    cl->addWidget(verifyBtn);
    cl->addWidget(rebuildBtn);
    cl->addStretch(1);

    // ---- right: entries table + explanation ----
    m_table = ui::makeTable(this);
    m_text = ui::textView(this);
    auto *tl = new QVBoxLayout;
    tl->addWidget(m_table);
    auto *xl = new QVBoxLayout;
    xl->addWidget(m_text);
    auto *right = new QVBoxLayout;
    right->setSpacing(10);
    right->addWidget(ui::group("Index entries", tl, this), 3);
    right->addWidget(ui::group("Structure, operation trace and explanation", xl, this), 2);

    root->addWidget(controls);
    root->addLayout(right, 1);

    connect(m_type, &QComboBox::currentIndexChanged, this, [this](int) { onTypeChanged(); });
    connect(m_entity, &QComboBox::currentIndexChanged, this, [this](int) { render(true, QString()); });
    connect(showBtn, &QPushButton::clicked, this, [this]() { render(true, "Index rebuilt in memory from the current data."); });
    connect(searchBtn, &QPushButton::clicked, this, [this]() { searchKey(); });
    connect(m_key, &QLineEdit::returnPressed, this, [this]() { searchKey(); });
    connect(insertBtn, &QPushButton::clicked, this, [this]() { insertKey(); });
    connect(verifyBtn, &QPushButton::clicked, this, [this]() { verify(); });
    connect(rebuildBtn, &QPushButton::clicked, this, [this]() { rebuildFiles(); });
    onTypeChanged();                      // sets the parameter label for the first index type and draws it
}

void IndexPage::onTypeChanged()
{
    int t = m_type->currentIndex();
    if (t == 2) { m_paramLabel->setText("Block size (entries per block)"); m_param->setRange(2, 16); m_param->setValue(4); }
    else if (t == 3) { m_paramLabel->setText("Minimum degree t (max keys = 2t-1)"); m_param->setRange(2, 8); m_param->setValue(2); }
    else if (t == 4) { m_paramLabel->setText("Order (max children per node)"); m_param->setRange(3, 16); m_param->setValue(4); }
    else { m_paramLabel->setText("(no parameter for this index)"); }
    m_param->setEnabled(t >= 2);
    render(true, QString());
}

void IndexPage::render(bool rebuildTrees, const QString &headline)
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    int type = m_type->currentIndex();
    const std::vector<IndexEntry> &prim = primaryOf(m_db, e);
    QStringList lines;
    if (!headline.isEmpty()) lines << headline << "";
    QList<QStringList> rows;

    if (type == 0) {
        for (size_t i = 0; i < prim.size() && i < 3000; ++i)
            rows << (QStringList() << QString::number(i) << QString::number(prim[i].key) << QString::number(prim[i].loc));
        ui::fillTable(m_table, QStringList() << "Position" << "Key (ID)" << "Byte offset in data file", rows);
        lines << "PRIMARY INDEX on " + ui::q(entityFileName(e));
        lines << QString("Entries: %1, kept sorted by key and saved in its own index file.").arg(prim.size());
        lines << "Search = binary search on the sorted entries, then one read of the data file at the stored offset.";
        lines << "Maintenance: add -> insert entry; update -> offset changes only if the record moved; delete -> entry removed.";
    } else if (type == 1) {
        const std::vector<SecondaryEntry> &sec = secondaryOf(m_db, e);
        for (size_t i = 0; i < sec.size() && i < 3000; ++i)
            rows << (QStringList() << QString::number(i) << ui::q(sec[i].key) << QString::number(sec[i].id));
        ui::fillTable(m_table, QStringList() << "Position" << "Secondary key" << "Record ID", rows);
        lines << "SECONDARY INDEX on " + ui::q(entityFileName(e));
        lines << (e == Entity::Registrations ? "Key: event ID (zero padded) -> finds all registrations of an event."
                                              : "Key: lower-case name -> finds records by name or name prefix.");
        lines << QString("Entries: %1. Several records may share one key, so the entry list points to record IDs;").arg(sec.size());
        lines << "each ID is then resolved through the primary index.";
    } else if (type == 2) {
        m_multi.build(prim, static_cast<size_t>(m_param->value()));
        const std::vector<std::vector<IndexEntry>> &lv = m_multi.levels();
        for (size_t l = lv.size(); l-- > 0;)
            for (size_t i = 0; i < lv[l].size() && rows.size() < 3000; ++i)
                rows << (QStringList() << QString::number(l) << QString::number(i) << QString::number(lv[l][i].key)
                                       << (l == 0 ? "data offset " + QString::number(lv[l][i].loc)
                                                  : "block " + QString::number(lv[l][i].loc) + " of level " + QString::number(l - 1)));
        ui::fillTable(m_table, QStringList() << "Level" << "Entry" << "Key" << "Points to", rows);
        lines << "MULTILEVEL INDEX (like ISAM) on " + ui::q(entityFileName(e));
        lines << QString("Block size %1, levels %2.").arg(m_multi.blockSize()).arg(m_multi.levelCount());
        for (size_t l = lv.size(); l-- > 0;)
            lines << QString("  Level %1: %2 entries%3").arg(l).arg(lv[l].size()).arg(l == 0 ? " (the primary index)" : "");
        lines << "Search starts at the top level, picks one block per level and so reads only a few entries.";
    } else {
        if (rebuildTrees) {
            if (type == 3) {
                m_btree = BTree(m_param->value());
                for (size_t i = 0; i < prim.size(); ++i) m_btree.insert(prim[i].key, prim[i].loc);
            } else {
                m_bplus = BPlusTree(m_param->value());
                for (size_t i = 0; i < prim.size(); ++i) m_bplus.insert(prim[i].key, prim[i].loc);
            }
        }
        if (type == 3) {
            std::vector<int32_t> keys = m_btree.inorder();
            for (size_t i = 0; i < keys.size() && i < 3000; ++i) {
                int64_t v = 0;
                int visits = 0;
                m_btree.search(keys[i], v, visits);
                rows << (QStringList() << QString::number(i) << QString::number(keys[i]) << QString::number(v));
            }
            lines << "B-TREE (minimum degree t = " + QString::number(m_btree.minDegree()) + ") built from " + ui::q(entityFileName(e));
            lines << QString("Keys: %1, height: %2, nodes: %3").arg(m_btree.size()).arg(m_btree.height()).arg(m_btree.nodeCount());
            lines << "Every node holds between t-1 and 2t-1 keys; a full node splits and its middle key moves up.";
            lines << "";
            std::vector<std::string> lv = m_btree.levels();
            for (size_t i = 0; i < lv.size(); ++i) {
                QString line = ui::q(lv[i]);
                if (line.size() > 400) line = line.left(400) + " ...";
                lines << "Level " + QString::number(i) + ": " + line;
            }
        } else {
            int leaves = 0;
            std::vector<std::pair<int32_t, int64_t>> all = m_bplus.rangeScan(-2147483647, 2147483647, leaves);
            for (size_t i = 0; i < all.size() && i < 3000; ++i)
                rows << (QStringList() << QString::number(i) << QString::number(all[i].first) << QString::number(all[i].second));
            lines << "B+ TREE (order " + QString::number(m_bplus.order()) + ") built from " + ui::q(entityFileName(e));
            lines << QString("Keys: %1, height: %2, nodes: %3, leaves: %4").arg(m_bplus.size()).arg(m_bplus.height())
                         .arg(m_bplus.nodeCount()).arg(leaves);
            lines << "All keys live in the leaves; the leaves are linked, so a range scan follows the chain.";
            lines << "";
            std::vector<std::string> lv = m_bplus.levels();
            for (size_t i = 0; i < lv.size(); ++i) {
                QString line = ui::q(lv[i]);
                if (line.size() > 400) line = line.left(400) + " ...";
                lines << "Level " + QString::number(i) + ": " + line;
            }
            QString chain = ui::q(m_bplus.leafChain());
            if (chain.size() > 400) chain = chain.left(400) + " ...";
            lines << "Leaf chain: " + chain;
        }
        ui::fillTable(m_table, QStringList() << "In-order position" << "Key (ID)" << "Value (data offset)", rows);
    }
    m_text->setPlainText(lines.join("\n"));
}

void IndexPage::insertKey()
{
    int type = m_type->currentIndex();
    if (type < 3) {
        ui::info(this, "Real index entries are created automatically when a record is added on the Events, Participants "
                       "or Registrations page.\nUse 'Insert key' with the B-Tree or B+ Tree to watch nodes split.");
        return;
    }
    bool ok = false;
    int key = m_key->text().trimmed().toInt(&ok);
    if (!ok || key < 1) { ui::warn(this, "Enter a positive whole number as the key."); return; }
    bool inserted = type == 3 ? m_btree.insert(key, 0) : m_bplus.insert(key, 0);
    QString msg = inserted ? QString("Key %1 inserted (demo key: only the tree in memory changes, no record is created; "
                                     "value 0 = no data offset).").arg(key)
                           : QString("Key %1 already exists. Duplicate keys are rejected.").arg(key);
    render(false, msg);
    m_db->log(ui::s(QString("%1 insert of key %2: %3").arg(type == 3 ? "B-Tree" : "B+ Tree").arg(key).arg(inserted ? "done" : "duplicate")));
}

void IndexPage::searchKey()
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    int type = m_type->currentIndex();
    QString text = m_key->text().trimmed();
    if (text.isEmpty()) { ui::warn(this, "Enter a key to search for."); return; }
    QStringList lines;
    QString summary;
    bool ok = false;
    int key = text.toInt(&ok);
    if (type != 1 && !ok) { ui::warn(this, "This index needs a whole number as the key."); return; }

    if (type == 0) {
        int cmp = 0;
        int64_t loc = 0;
        bool found = false;
        const std::vector<IndexEntry> &prim = primaryOf(m_db, e);
        size_t lo = 0, hi = prim.size();                 // same binary search as PrimaryIndex::find
        while (lo < hi) {
            size_t mid = lo + (hi - lo) / 2;
            ++cmp;
            if (prim[mid].key < key) lo = mid + 1; else hi = mid;
        }
        if (lo < prim.size() && prim[lo].key == key) { found = true; loc = prim[lo].loc; }
        lines << "Primary index: binary search over " + QString::number(prim.size()) + " entries";
        lines << QString("Comparisons: %1").arg(cmp);
        lines << (found ? QString("Found: key %1 is stored at byte offset %2.").arg(key).arg(loc) : QString("Key %1 is not in the index.").arg(key));
        if (found) m_table->selectRow(static_cast<int>(lo < 3000 ? lo : 0));
        summary = QString("Primary index search for %1: %2, %3 comparisons").arg(key).arg(found ? "found" : "not found").arg(cmp);
    } else if (type == 1) {
        const std::vector<SecondaryEntry> &sec = secondaryOf(m_db, e);
        std::string prefix = e == Entity::Registrations && ok ? [&] { char b[16]; std::snprintf(b, sizeof(b), "%08d", key); return std::string(b); }()
                                                              : toLower(ui::s(text));
        std::vector<int32_t> ids;
        for (size_t i = 0; i < sec.size(); ++i)
            if (sec[i].key.compare(0, prefix.size(), prefix) == 0) ids.push_back(sec[i].id);
        lines << "Secondary index: keys starting with \"" + ui::q(prefix) + "\"";
        lines << QString("Matching entries: %1").arg(ids.size());
        QString idText;
        for (size_t i = 0; i < ids.size() && i < 40; ++i) idText += (i ? ", " : "") + QString::number(ids[i]);
        lines << "Record IDs: " + (idText.isEmpty() ? QString("none") : idText) + (ids.size() > 40 ? " ..." : "");
        summary = QString("Secondary index search '%1': %2 matching entries").arg(text).arg(ids.size());
    } else if (type == 2) {
        int64_t loc = 0;
        size_t scanned = 0;
        std::vector<std::string> trace;
        bool found = m_multi.lookup(key, loc, scanned, trace);
        lines << "Multilevel index lookup for key " + QString::number(key);
        for (size_t i = 0; i < trace.size(); ++i) lines << "  " + ui::q(trace[i]);
        lines << QString("Entries scanned in total: %1 (a plain scan would need up to %2)").arg(scanned).arg(primaryOf(m_db, e).size());
        lines << (found ? QString("Found at byte offset %1.").arg(loc) : QString("Key not found."));
        summary = QString("Multilevel index search for %1: %2, %3 entries scanned").arg(key).arg(found ? "found" : "not found").arg(scanned);
    } else {
        int64_t v = 0;
        int visits = 0;
        bool found = type == 3 ? m_btree.search(key, v, visits) : m_bplus.search(key, v, visits);
        QString name = type == 3 ? "B-Tree" : "B+ Tree";
        lines << name + " search for key " + QString::number(key);
        lines << QString("Nodes visited: %1 (tree height %2)").arg(visits).arg(type == 3 ? m_btree.height() : m_bplus.height());
        lines << (found ? QString("Found: value (data offset) = %1").arg(v) : QString("Key not found."));
        if (type == 4 && found) {
            int leaves = 0;
            std::vector<std::pair<int32_t, int64_t>> r = m_bplus.rangeScan(key, key + 9, leaves);
            QString ks;
            for (size_t i = 0; i < r.size(); ++i) ks += (i ? ", " : "") + QString::number(r[i].first);
            lines << QString("Range scan %1..%2 along the leaf chain (%3 leaf/leaves): %4").arg(key).arg(key + 9).arg(leaves).arg(ks);
        }
        summary = QString("%1 search for %2: %3, %4 nodes visited").arg(name).arg(key).arg(found ? "found" : "not found").arg(visits);
    }
    m_text->setPlainText(lines.join("\n"));
    m_db->noteResult("Index search", ui::s(summary));
    m_db->log(ui::s(summary));
}

void IndexPage::verify()
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    std::vector<std::string> rep;
    bool ok = e == Entity::Events ? m_db->events.verifyIndexes(rep)
              : e == Entity::Participants ? m_db->participants.verifyIndexes(rep)
                                          : m_db->registrations.verifyIndexes(rep);
    QStringList lines;
    lines << "Index verification for " + ui::q(entityFileName(e)) << "";
    for (size_t i = 0; i < rep.size(); ++i) lines << ui::q(rep[i]);
    m_text->setPlainText(lines.join("\n"));
    m_db->noteResult("Index verification (" + entityFileName(e) + ")", ok ? "consistent" : "INCONSISTENT");
    m_db->log("Index verification of " + entityFileName(e) + ": " + (ok ? "consistent" : "inconsistent"));
}

void IndexPage::rebuildFiles()
{
    Entity e = static_cast<Entity>(m_entity->currentIndex());
    if (e == Entity::Events) { m_db->events.rebuildIndexes(); m_db->events.saveIndexes(); }
    else if (e == Entity::Participants) { m_db->participants.rebuildIndexes(); m_db->participants.saveIndexes(); }
    else { m_db->registrations.rebuildIndexes(); m_db->registrations.saveIndexes(); }
    m_db->log("Index files of " + entityFileName(e) + " rebuilt from the data file");
    render(true, "Index files were rebuilt by scanning " + ui::q(entityFileName(e)) + " from start to end and saved.");
}
