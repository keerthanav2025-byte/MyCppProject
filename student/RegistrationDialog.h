// RegistrationDialog.h - the registration wizard of the Student Portal.
//   Event details -> Your details -> Review -> Payment (SIMULATED) -> Ticket
// The registration record is created (as Pending, seat held) when the student confirms the review;
// the ticket is issued only after the simulated payment succeeds.
#pragma once

#include <QDialog>

#include "StudentService.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

class RegistrationDialog : public QDialog
{
public:
    // New registration for an event
    RegistrationDialog(evara::StudentService *svc, int eventId, QWidget *parent = nullptr);
    // Finish the payment of an existing Pending registration
    RegistrationDialog(evara::StudentService *svc, const evara::Registration &pending, QWidget *parent = nullptr);

    void reject() override;          // closing while a registration is Pending asks what to do

private:
    enum Page { PageEvent = 0, PageForm, PageReview, PagePayment, PageDone };

    void build();
    void goTo(int page);
    void onNext();
    void onBack();
    void showEventText();
    void fillReview();
    void updateReviewAmount();
    void doPay(evara::PayOutcome outcome);
    bool askPayLater();

    evara::StudentService *svc_;
    evara::EventView ev_;
    evara::StudentDetails d_;
    evara::Registration reg_;
    bool created_ = false;
    bool done_ = false;

    QLabel *stepTitle_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    QLabel *eventText_ = nullptr, *seatNote_ = nullptr;
    QLineEdit *name_ = nullptr, *email_ = nullptr, *phone_ = nullptr, *college_ = nullptr;
    QLabel *formError_ = nullptr;
    QComboBox *typeCombo_ = nullptr;
    QLabel *reviewText_ = nullptr, *reviewAmount_ = nullptr;
    QLabel *payAmount_ = nullptr, *payMessage_ = nullptr, *payEvent_ = nullptr;
    QComboBox *methodCombo_ = nullptr;
    QVBoxLayout *doneLayout_ = nullptr;
    QLabel *doneTitle_ = nullptr;
    QPushButton *back_ = nullptr, *next_ = nullptr, *close_ = nullptr;
};
