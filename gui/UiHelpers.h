// UiHelpers.h - small helper functions shared by all pages (tables, buttons, style).
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <string>

#include "Algorithms.h"

class QComboBox;
class QFrame;
class QGroupBox;
class QLabel;
class QLayout;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QWidget;

namespace ui {

QString q(const std::string &s);          // std::string (UTF-8) -> QString
std::string s(const QString &text);       // QString -> std::string (UTF-8)
QString styleSheet();                     // the one stylesheet for the whole application
QString bytesText(qint64 bytes);          // 1536 -> "1.5 KB"
QString rupees(qint64 paise);             // 125050 -> "1250.50"
std::string dataDirectory();              // "data" folder next to the program (or EVARA_DATA_DIR if set)
QString studentStyleSheet();              // common style + the student portal additions
void colorStatusColumn(QTableWidget *t, int column);   // Confirmed green, Pending amber, Cancelled red

QTableWidget *makeTable(QWidget *parent);
void fillTable(QTableWidget *t, const evara::Table &data, size_t maxRows = 3000);
void fillTable(QTableWidget *t, const QStringList &headers, const QList<QStringList> &rows);

QGroupBox *group(const QString &title, QLayout *inner, QWidget *parent = nullptr);
QPushButton *button(const QString &text, QWidget *parent = nullptr, bool secondary = false);
QLabel *note(const QString &text, QWidget *parent = nullptr);
QFrame *indicator(const QString &caption, QLabel **valueOut, QWidget *parent = nullptr);
QPlainTextEdit *textView(QWidget *parent = nullptr);
QComboBox *entityCombo(QWidget *parent = nullptr);   // Events / Participants / Registrations

void warn(QWidget *parent, const QString &text);
void info(QWidget *parent, const QString &text);
bool confirm(QWidget *parent, const QString &text);

} // namespace ui
