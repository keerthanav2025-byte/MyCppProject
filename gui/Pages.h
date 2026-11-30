// Pages.h - the 12 pages of the EVARA window. Each page is a QWidget that builds its own
// layout and talks only to the evara::Database engine (no file code lives here).
// refresh() is called every time the page is shown, so it always displays current data.
#pragma once

#include <QList>
#include <QStringList>
#include <QWidget>
#include <functional>
#include <vector>

#include "Algorithms.h"
#include "Database.h"
#include "Trees.h"

class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;

class PageBase : public QWidget
{
public:
    explicit PageBase(evara::Database *db, QWidget *parent = nullptr) : QWidget(parent), m_db(db) {}
    virtual void refresh() {}

protected:
    evara::Database *m_db;
};

// ------------------------------------------------------------ 1. Dashboard
class DashboardPage : public PageBase
{
public:
    DashboardPage(evara::Database *db, std::function<void(int)> goTo, QWidget *parent = nullptr);
    void refresh() override;

private:
    std::function<void(int)> m_goTo;
    QLabel *m_events = nullptr, *m_participants = nullptr, *m_registrations = nullptr, *m_tickets = nullptr;
    QListWidget *m_activity = nullptr;
    QTableWidget *m_files = nullptr;
};

// -------------------------------------------------------------- 2. Events
class EventsPage : public PageBase
{
public:
    explicit EventsPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override { reload(QString()); }

private:
    void reload(const QString &message);
    void clearForm();
    void readForm(evara::Event &e, evara::EventInfo &info) const;
    void onSelect();

    QLineEdit *m_id, *m_name, *m_venue;
    QComboBox *m_category;
    QPlainTextEdit *m_description;
    QDateEdit *m_date;
    QSpinBox *m_capacity;
    QDoubleSpinBox *m_price;
    QTableWidget *m_table;
    QLabel *m_status;
};

// ---------------------------------------------------------- 3. Participants
class ParticipantsPage : public PageBase
{
public:
    explicit ParticipantsPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override { showAll(); }

private:
    void showAll();
    void search();
    void clearForm();
    void readForm(evara::Participant &p) const;
    void onSelect();

    QLineEdit *m_searchEdit, *m_id, *m_name, *m_email, *m_phone, *m_college;
    QComboBox *m_searchMode;
    QTableWidget *m_table;
    QLabel *m_status;
};

// ------------------------------------------------ 4. Registrations & Tickets
class RegistrationsPage : public PageBase
{
public:
    explicit RegistrationsPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override;

private:
    void updatePreview();
    void reload();

    QSpinBox *m_participantId, *m_eventId;
    QComboBox *m_type, *m_status;
    QLabel *m_participantInfo, *m_eventInfo, *m_amount, *m_message;
    QTableWidget *m_regTable, *m_ticketTable;
};

// --------------------------------------------------------- 5. File Access
class FileAccessPage : public PageBase
{
public:
    explicit FileAccessPage(evara::Database *db, QWidget *parent = nullptr);

private:
    evara::Entity entity() const;
    void show(const evara::AccessResult &r, const QString &method);

    QComboBox *m_entity;
    QSpinBox *m_rows, *m_rrn, *m_id, *m_startKey, *m_count;
    QTableWidget *m_table;
    QPlainTextEdit *m_details;
};

// ------------------------------------------------------------- 6. Search
class SearchPage : public PageBase
{
public:
    explicit SearchPage(evara::Database *db, QWidget *parent = nullptr);

private:
    void fillFields();
    void run();

    QComboBox *m_entity, *m_field, *m_method;
    QLineEdit *m_key;
    QTableWidget *m_table;
    QPlainTextEdit *m_report;
};

// ------------------------------------------------- 7. Sorting & Heap Sort
class SortingPage : public PageBase
{
public:
    explicit SortingPage(evara::Database *db, QWidget *parent = nullptr);

private:
    void fillFields();
    void run();

    QComboBox *m_entity, *m_field, *m_order;
    QTableWidget *m_original, *m_sorted;
    QPlainTextEdit *m_stats;
};

// ------------------------------------------------------ 8. Buffer Processing
class BufferPage : public PageBase
{
public:
    explicit BufferPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override { updateFileInfo(); }

private:
    void updateFileInfo();
    void run(bool buffered);

    QSpinBox *m_bufferSize, *m_generateCount;
    QLabel *m_fileInfo, *m_slotCaption;
    std::vector<QLabel *> m_slots;
    QTableWidget *m_history;
    QPlainTextEdit *m_status;
    QList<QStringList> m_historyRows;
    bool m_haveUnbuffered = false;
    evara::BufferRun m_lastUnbuffered;
};

// ------------------------------------------------ 9. File Matching & Merging
class MatchMergePage : public PageBase
{
public:
    explicit MatchMergePage(evara::Database *db, QWidget *parent = nullptr);

private:
    void runMatch();
    void runMerge();

    QComboBox *m_matchType;
    QGroupBox *m_leftBox, *m_rightBox;
    QTableWidget *m_left, *m_right, *m_out, *m_runs, *m_merged;
    QLabel *m_matchSummary;
    QSpinBox *m_runCount;
    QPlainTextEdit *m_mergeStats;
};

// ------------------------------------------------------ 10. Index Management
class IndexPage : public PageBase
{
public:
    explicit IndexPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override { render(true, QString()); }

private:
    void render(bool rebuildTrees, const QString &headline);
    void onTypeChanged();
    void insertKey();
    void searchKey();
    void verify();
    void rebuildFiles();

    QComboBox *m_entity, *m_type;
    QSpinBox *m_param;
    QLabel *m_paramLabel;
    QLineEdit *m_key;
    QTableWidget *m_table;
    QPlainTextEdit *m_text;
    evara::BTree m_btree;
    evara::BPlusTree m_bplus;
    evara::MultiLevelIndex m_multi;
};

// ------------------------------------------------ 11. Payments & Revenue
class PaymentsPage : public PageBase
{
public:
    explicit PaymentsPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override;

private:
    QLabel *m_revenue, *m_registrations, *m_payments, *m_refunds;
    QTableWidget *m_events, *m_paymentLog;
    QPlainTextEdit *m_report;
};

// ------------------------------------------------ 12. Reports & File Stats
class ReportsPage : public PageBase
{
public:
    explicit ReportsPage(evara::Database *db, QWidget *parent = nullptr);
    void refresh() override;

private:
    QLabel *m_dataSize, *m_indexSize, *m_records, *m_operations;
    QTableWidget *m_files, *m_counters, *m_results;
    QPlainTextEdit *m_report;
};

// -------------------------------------------------------------- 13. About
class AboutPage : public PageBase
{
public:
    explicit AboutPage(evara::Database *db, QWidget *parent = nullptr);
};
