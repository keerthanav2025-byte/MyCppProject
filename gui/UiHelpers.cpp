#include "UiHelpers.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QBrush>
#include <QColor>
#include <QFrame>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace ui {

QString q(const std::string &s) { return QString::fromUtf8(s.c_str()); }
std::string s(const QString &text) { return text.toStdString(); }

QString bytesText(qint64 b)
{
    if (b < 1024) return QString::number(b) + " B";
    if (b < 1024 * 1024) return QString::number(b / 1024.0, 'f', 1) + " KB";
    return QString::number(b / (1024.0 * 1024.0), 'f', 2) + " MB";
}

QString rupees(qint64 paise)
{
    return QString::number(paise / 100) + "." + QString("%1").arg(paise % 100, 2, 10, QChar('0'));
}

std::string dataDirectory()
{
    QByteArray env = qgetenv("EVARA_DATA_DIR");
    if (!env.isEmpty()) return env.toStdString();
    return (QCoreApplication::applicationDirPath() + "/data").toStdString();
}

void colorStatusColumn(QTableWidget *t, int column)
{
    for (int r = 0; r < t->rowCount(); ++r) {
        QTableWidgetItem *it = t->item(r, column);
        if (!it) continue;
        QString v = it->text();
        if (v == "Confirmed") it->setForeground(QBrush(QColor("#15803D")));
        else if (v == "Pending") it->setForeground(QBrush(QColor("#B45309")));
        else if (v == "Cancelled") it->setForeground(QBrush(QColor("#B91C1C")));
    }
}

QTableWidget *makeTable(QWidget *parent)
{
    auto *t = new QTableWidget(parent);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->setSelectionMode(QAbstractItemView::SingleSelection);
    t->setAlternatingRowColors(true);
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setStretchLastSection(true);
    t->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    t->setWordWrap(false);
    return t;
}

void fillTable(QTableWidget *t, const QStringList &headers, const QList<QStringList> &rows)
{
    t->clear();
    t->setColumnCount(static_cast<int>(headers.size()));
    t->setHorizontalHeaderLabels(headers);
    t->setRowCount(static_cast<int>(rows.size()));
    for (int r = 0; r < rows.size(); ++r)
        for (int c = 0; c < rows[r].size() && c < headers.size(); ++c)
            t->setItem(r, c, new QTableWidgetItem(rows[r][c]));
    if (rows.size() <= 500) t->resizeColumnsToContents();
    // let the last column take all remaining width, so the table always fills its panel
    if (headers.size() > 0) t->horizontalHeader()->setSectionResizeMode(static_cast<int>(headers.size()) - 1, QHeaderView::Stretch);
}

void fillTable(QTableWidget *t, const evara::Table &data, size_t maxRows)
{
    QStringList headers;
    for (size_t c = 0; c < data.cols.size(); ++c) headers << q(data.cols[c].name);
    QList<QStringList> rows;
    size_t n = data.rows.size() < maxRows ? data.rows.size() : maxRows;
    for (size_t r = 0; r < n; ++r) {
        QStringList row;
        for (size_t c = 0; c < data.rows[r].size(); ++c) row << q(data.rows[r][c]);
        rows << row;
    }
    fillTable(t, headers, rows);
}

QGroupBox *group(const QString &title, QLayout *inner, QWidget *parent)
{
    auto *g = new QGroupBox(title, parent);
    g->setLayout(inner);
    return g;
}

QPushButton *button(const QString &text, QWidget *parent, bool secondary)
{
    auto *b = new QPushButton(text, parent);
    if (secondary) b->setObjectName("secondary");
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

QLabel *note(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName("statusNote");
    l->setWordWrap(true);
    return l;
}

QFrame *indicator(const QString &caption, QLabel **valueOut, QWidget *parent)
{
    auto *box = new QFrame(parent);
    box->setObjectName("indicator");
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(2);
    auto *value = new QLabel("0", box);
    value->setObjectName("indicatorValue");
    auto *cap = new QLabel(caption, box);
    cap->setObjectName("indicatorCaption");
    layout->addWidget(value);
    layout->addWidget(cap);
    if (valueOut) *valueOut = value;
    return box;
}

QPlainTextEdit *textView(QWidget *parent)
{
    auto *t = new QPlainTextEdit(parent);
    t->setReadOnly(true);
    t->setLineWrapMode(QPlainTextEdit::NoWrap);
    return t;
}

QComboBox *entityCombo(QWidget *parent)
{
    auto *c = new QComboBox(parent);
    c->addItems(QStringList() << "Events" << "Participants" << "Registrations");
    return c;
}

void warn(QWidget *parent, const QString &text) { QMessageBox::warning(parent, "EVARA", text); }
void info(QWidget *parent, const QString &text) { QMessageBox::information(parent, "EVARA", text); }
bool confirm(QWidget *parent, const QString &text)
{
    return QMessageBox::question(parent, "EVARA", text) == QMessageBox::Yes;
}

QString styleSheet()
{
    return QString::fromUtf8(R"CSS(
        QMainWindow { background: #F5F6FA; }
        QDialog { background: #F5F6FA; }
        QLabel { color: #374151; }
        QCheckBox { color: #374151; spacing: 6px; }

        /* ---------- Sidebar ---------- */
        QWidget#sidebar { background: #1E1B4B; }
        QLabel#logo { color: #FFFFFF; font-size: 32px; font-weight: bold; padding: 30px 24px 0px 24px; }
        QLabel#tagline { color: #A5B4FC; font-size: 13px; padding: 4px 24px 26px 24px; }
        QListWidget#navList { background: transparent; border: none; outline: none; }
        QListWidget#navList::item {
            color: #E0E7FF; font-size: 15px; padding: 6px 26px; border-left: 4px solid transparent;
        }
        QListWidget#navList::item:hover { background: #312E81; }
        QListWidget#navList::item:selected {
            background: #312E81; color: #FFFFFF; font-weight: bold; border-left: 4px solid #F97316;
        }

        /* ---------- Page headings ---------- */
        QStackedWidget#pages { background: #F5F6FA; }
        QLabel#pageTitle { color: #1E1B4B; font-size: 24px; font-weight: bold; }
        QLabel#pageText { color: #4B5563; font-size: 13px; }
        QLabel#statusNote { color: #6B7280; font-size: 12px; }

        /* ---------- Summary indicators ---------- */
        QFrame#indicator {
            background: #FFFFFF; border: 1px solid #D1D5DB; border-left: 3px solid #312E81; border-radius: 3px;
        }
        QLabel#indicatorValue { color: #1E1B4B; font-size: 22px; font-weight: bold; }
        QLabel#indicatorCaption { color: #6B7280; font-size: 12px; }

        /* ---------- Buffer slots ---------- */
        QLabel#slot {
            background: #E0E7FF; color: #1E1B4B; border: 1px solid #312E81; border-radius: 2px;
            padding: 8px 4px; min-width: 44px; font-size: 12px;
        }
        QLabel#slotEmpty {
            background: #F3F4F6; color: #9CA3AF; border: 1px dashed #9CA3AF; border-radius: 2px;
            padding: 8px 4px; min-width: 44px; font-size: 12px;
        }

        /* ---------- Group boxes ---------- */
        QGroupBox {
            background: #FFFFFF; border: 1px solid #D1D5DB; border-radius: 4px;
            margin-top: 14px; padding: 16px 12px 12px 12px; font-weight: bold; color: #1E1B4B;
        }
        QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }
        QGroupBox QLabel { color: #374151; font-weight: normal; }
        QGroupBox QLabel#indicatorValue { color: #1E1B4B; font-weight: bold; }

        /* ---------- Inputs ---------- */
        QLineEdit, QDateEdit, QSpinBox, QDoubleSpinBox, QComboBox {
            background: #FFFFFF; color: #111827; border: 1px solid #C7CBD4; border-radius: 3px;
            padding: 5px 6px; min-height: 20px; font-weight: normal;
        }
        QLineEdit:focus, QDateEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus {
            border: 1px solid #4F46E5;
        }
        QLineEdit:read-only { background: #F3F4F6; color: #6B7280; }
        QComboBox QAbstractItemView { background: #FFFFFF; color: #111827; selection-background-color: #E0E7FF; selection-color: #1E1B4B; }

        /* ---------- Buttons ---------- */
        QPushButton {
            background: #312E81; color: #FFFFFF; border: 1px solid #312E81; border-radius: 3px;
            padding: 7px 16px; font-weight: normal;
        }
        QPushButton:hover { background: #4338CA; border: 1px solid #4338CA; }
        QPushButton:disabled { background: #E5E7EB; color: #9CA3AF; border: 1px solid #E5E7EB; }
        QPushButton#secondary { background: #FFFFFF; color: #312E81; }
        QPushButton#secondary:hover { background: #EEF0F6; }

        /* ---------- Tables, lists, text ---------- */
        QTableWidget {
            background: #FFFFFF; alternate-background-color: #F9FAFB; color: #111827;
            border: 1px solid #D1D5DB; gridline-color: #E5E7EB;
            selection-background-color: #E0E7FF; selection-color: #1E1B4B; font-weight: normal;
        }
        QHeaderView::section {
            background: #EEF0F6; color: #1E1B4B; padding: 6px; border: none;
            border-bottom: 1px solid #D1D5DB; font-weight: bold;
        }
        QListWidget#activityList {
            background: #FFFFFF; color: #374151; border: 1px solid #D1D5DB; font-weight: normal; outline: none;
        }
        QListWidget#activityList::item { padding: 5px 8px; }
        QPlainTextEdit {
            background: #FFFFFF; color: #111827; border: 1px solid #D1D5DB; border-radius: 3px;
            font-family: Consolas, "Courier New", monospace; font-size: 12px; font-weight: normal;
        }

        /* ---------- Tabs ---------- */
        QTabWidget::pane { border: 1px solid #D1D5DB; background: #FFFFFF; top: -1px; }
        QTabBar::tab {
            background: #EEF0F6; color: #1E1B4B; padding: 7px 16px; border: 1px solid #D1D5DB; border-bottom: none;
            margin-right: 2px;
        }
        QTabBar::tab:selected { background: #FFFFFF; font-weight: bold; }
    )CSS");
}

QString studentStyleSheet()
{
    return styleSheet() + QString::fromUtf8(R"CSS(
        QWidget#studentRoot { background: #F5F6FA; }
        QStackedWidget#studentPages { background: #F5F6FA; }
        QWidget#cardHost { background: #F5F6FA; }
        QScrollArea { border: none; background: transparent; }

        QFrame#studentHeader { background: #FFFFFF; border-bottom: 1px solid #D1D5DB; }
        QLabel#brand { color: #1E1B4B; font-size: 24px; font-weight: bold; }
        QLabel#brandSub { color: #F97316; font-size: 12px; font-weight: bold; }
        QLabel#simNotice { color: #92400E; background: #FEF3C7; border: 1px solid #F59E0B; padding: 4px 10px; font-size: 12px; }
        QPushButton#navTab {
            background: transparent; color: #4B5563; border: none; border-bottom: 3px solid transparent;
            border-radius: 0px; padding: 10px 18px; font-size: 14px;
        }
        QPushButton#navTab:hover { color: #1E1B4B; background: #F5F6FA; }
        QPushButton#navTab:checked { color: #1E1B4B; border-bottom: 3px solid #F97316; background: transparent; }

        QFrame#eventCard { background: #FFFFFF; border: 1px solid #D1D5DB; border-top: 4px solid #312E81; border-radius: 4px; }
        QLabel#badge { background: #EEF0F6; color: #312E81; border-radius: 8px; padding: 2px 10px; font-size: 11px; font-weight: bold; }
        QLabel#cardDate { color: #1E1B4B; font-weight: bold; font-size: 13px; }
        QLabel#cardTitle { color: #111827; font-size: 17px; font-weight: bold; }
        QLabel#cardMeta { color: #4B5563; font-size: 12px; }
        QLabel#cardDesc { color: #6B7280; font-size: 12px; }
        QLabel#cardPrice { color: #312E81; font-size: 16px; font-weight: bold; }
        QLabel#seatsOk { color: #15803D; font-size: 12px; font-weight: bold; }
        QLabel#seatsLow { color: #B45309; font-size: 12px; font-weight: bold; }
        QLabel#seatsOut { color: #B91C1C; font-size: 12px; font-weight: bold; }

        QLabel#stepTitle { color: #1E1B4B; font-size: 18px; font-weight: bold; }
        QLabel#errorText { color: #B91C1C; font-size: 12px; }
        QLabel#okText { color: #15803D; font-size: 13px; font-weight: bold; }
        QLabel#bigAmount { color: #1E1B4B; font-size: 26px; font-weight: bold; }
        QLabel#simBanner {
            color: #92400E; background: #FEF3C7; border: 1px solid #F59E0B; border-radius: 3px; padding: 10px; font-size: 12px;
        }

        QFrame#ticket { background: #FFFFFF; border: 2px dashed #312E81; border-left: 8px solid #F97316; border-radius: 4px; }
        QLabel#ticketHead { color: #312E81; font-size: 12px; font-weight: bold; }
        QLabel#ticketEvent { color: #111827; font-size: 20px; font-weight: bold; }
        QLabel#ticketId { color: #1E1B4B; font-size: 18px; font-weight: bold; font-family: Consolas, "Courier New", monospace; }
        QLabel#ticketValid { color: #FFFFFF; background: #15803D; border-radius: 3px; padding: 3px 10px; font-weight: bold; }
        QLabel#ticketVoid { color: #FFFFFF; background: #B91C1C; border-radius: 3px; padding: 3px 10px; font-weight: bold; }
        QLabel#ticketKey { color: #6B7280; font-size: 11px; }
        QLabel#ticketVal { color: #111827; font-size: 13px; font-weight: bold; }
    )CSS");
}

} // namespace ui
