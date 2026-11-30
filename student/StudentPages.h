// StudentPages.h - the three pages of the Student Portal.
#pragma once

#include <QString>
#include <QWidget>
#include <functional>

#include "StudentService.h"

class QCheckBox;
class QComboBox;
class QFrame;
class QGridLayout;
class QGroupBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

// ---- Discover Events: filter bar and a grid of event cards ----
class DiscoverPage : public QWidget
{
public:
    DiscoverPage(evara::StudentService *svc, QWidget *parent = nullptr);
    void refresh(bool force);                   // force = rebuild the cards even if nothing changed
    std::function<void()> onChanged;            // called after the student registered something

private:
    QFrame *makeCard(const evara::EventView &v);
    void openEvent(int eventId);

    evara::StudentService *m_svc;
    QLineEdit *m_search;
    QComboBox *m_category, *m_sort;
    QCheckBox *m_available;
    QLabel *m_count;
    QWidget *m_host;
    QGridLayout *m_grid;
    QString m_signature;
};

// ---- My Registrations: verification by email + phone, then the student's own registrations ----
class MyRegistrationsPage : public QWidget
{
public:
    MyRegistrationsPage(evara::StudentService *svc, QWidget *parent = nullptr);
    void refresh();
    std::function<void()> onChanged;

private:
    void verify();
    void logout();
    void reload();
    void updateButtons();
    int selectedRegistration() const;
    QString selectedStatus() const;

    evara::StudentService *m_svc;
    int m_participantId = 0;
    QWidget *m_verifyBox, *m_resultBox, *m_spacer;
    QLineEdit *m_email, *m_phone;
    QLabel *m_message, *m_who;
    QTableWidget *m_table;
    QPushButton *m_ticketBtn, *m_payBtn, *m_cancelBtn;
};

// ---- Help ----
class HelpPage : public QWidget
{
public:
    explicit HelpPage(QWidget *parent = nullptr);
};
