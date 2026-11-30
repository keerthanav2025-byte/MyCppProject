#include "RegistrationDialog.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include "TicketWidget.h"
#include "UiHelpers.h"

using namespace evara;

static QString esc(const std::string &s) { return ui::q(s).toHtmlEscaped(); }
static QString priceText(int32_t paise) { return paise == 0 ? QString("Free") : "Rs. " + ui::q(formatRupees(paise)); }

RegistrationDialog::RegistrationDialog(StudentService *svc, int eventId, QWidget *parent)
    : QDialog(parent), svc_(svc)
{
    bool found = svc_->eventView(eventId, ev_);
    build();
    if (!found) {
        QMessageBox::warning(this, "EVARA", "This event is no longer available.");
        QTimer::singleShot(0, this, [this]() { QDialog::reject(); });
        return;
    }
    showEventText();
    goTo(PageEvent);
}

RegistrationDialog::RegistrationDialog(StudentService *svc, const Registration &pending, QWidget *parent)
    : QDialog(parent), svc_(svc), reg_(pending), created_(true)
{
    svc_->eventView(pending.eventId, ev_);
    build();
    payEvent_->setText(ui::q(ev_.event.name) + " - " + ui::q(pending.ticketType) + " ticket");
    payAmount_->setText(priceText(pending.amountPaise));
    goTo(PagePayment);
}

void RegistrationDialog::build()
{
    setWindowTitle("Register for an event");
    setMinimumSize(560, 520);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(22, 18, 22, 16);
    root->setSpacing(10);

    stepTitle_ = new QLabel("", this);
    stepTitle_->setObjectName("stepTitle");
    root->addWidget(stepTitle_);

    stack_ = new QStackedWidget(this);
    root->addWidget(stack_, 1);

    // ---- page 0: event details ----
    auto *p0 = new QWidget;
    auto *l0 = new QVBoxLayout(p0);
    eventText_ = new QLabel(p0);
    eventText_->setTextFormat(Qt::RichText);
    eventText_->setWordWrap(true);
    eventText_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    seatNote_ = new QLabel(p0);
    l0->addWidget(eventText_, 1);
    l0->addWidget(seatNote_);
    stack_->addWidget(p0);

    // ---- page 1: student details ----
    auto *p1 = new QWidget;
    auto *l1 = new QVBoxLayout(p1);
    auto *form = new QFormLayout;
    form->setVerticalSpacing(10);
    name_ = new QLineEdit(p1);
    name_->setPlaceholderText("Full name");
    email_ = new QLineEdit(p1);
    email_->setPlaceholderText("name@example.com");
    phone_ = new QLineEdit(p1);
    phone_->setPlaceholderText("10 digit mobile number");
    college_ = new QLineEdit(p1);
    college_->setPlaceholderText("College / institution");
    form->addRow("Name", name_);
    form->addRow("Email", email_);
    form->addRow("Phone", phone_);
    form->addRow("College", college_);
    formError_ = new QLabel("", p1);
    formError_->setObjectName("errorText");
    formError_->setWordWrap(true);
    l1->addLayout(form);
    l1->addWidget(formError_);
    l1->addWidget(ui::note("Your email and phone number are used to find your registrations later "
                           "(Student Portal, 'My Registrations'). Nothing else is needed.", p1));
    l1->addStretch(1);
    stack_->addWidget(p1);

    // ---- page 2: review ----
    auto *p2 = new QWidget;
    auto *l2 = new QVBoxLayout(p2);
    reviewText_ = new QLabel(p2);
    reviewText_->setTextFormat(Qt::RichText);
    reviewText_->setWordWrap(true);
    reviewText_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    typeCombo_ = new QComboBox(p2);
    reviewAmount_ = new QLabel("", p2);
    reviewAmount_->setObjectName("bigAmount");
    auto *typeRow = new QHBoxLayout;
    typeRow->addWidget(new QLabel("Ticket type:", p2));
    typeRow->addWidget(typeCombo_);
    typeRow->addStretch(1);
    l2->addWidget(reviewText_);
    l2->addLayout(typeRow);
    l2->addWidget(new QLabel("Total amount to pay:", p2));
    l2->addWidget(reviewAmount_);
    l2->addWidget(ui::note("Continuing reserves your seat as PENDING. Your ticket is issued only after the payment succeeds.", p2));
    l2->addStretch(1);
    stack_->addWidget(p2);
    connect(typeCombo_, &QComboBox::currentIndexChanged, this, [this](int) { updateReviewAmount(); });

    // ---- page 3: simulated payment ----
    auto *p3 = new QWidget;
    auto *l3 = new QVBoxLayout(p3);
    auto *banner = new QLabel("SIMULATED PAYMENT - this is a college demonstration. No real money is transferred. "
                              "Do not enter real card numbers, UPI PINs, CVVs or bank passwords: none are asked for or stored.", p3);
    banner->setObjectName("simBanner");
    banner->setWordWrap(true);
    payEvent_ = new QLabel("", p3);
    payEvent_->setWordWrap(true);
    payAmount_ = new QLabel("", p3);
    payAmount_->setObjectName("bigAmount");
    methodCombo_ = new QComboBox(p3);
    methodCombo_->addItem("Simulated UPI", "UPI-SIM");
    methodCombo_->addItem("Simulated Card", "CARD-SIM");
    methodCombo_->addItem("Simulated Net Banking", "NETBANK-SIM");
    auto *methodRow = new QHBoxLayout;
    methodRow->addWidget(new QLabel("Payment method:", p3));
    methodRow->addWidget(methodCombo_);
    methodRow->addStretch(1);
    payMessage_ = new QLabel("", p3);
    payMessage_->setObjectName("errorText");
    payMessage_->setWordWrap(true);
    QPushButton *payBtn = ui::button("Pay now (simulate success)", p3);
    QPushButton *failBtn = ui::button("Simulate a failed payment", p3, true);
    QPushButton *cancelBtn = ui::button("Cancel payment", p3, true);
    auto *payRow = new QHBoxLayout;
    payRow->addWidget(payBtn);
    payRow->addWidget(failBtn);
    payRow->addWidget(cancelBtn);
    payRow->addStretch(1);
    l3->addWidget(banner);
    l3->addWidget(payEvent_);
    l3->addWidget(new QLabel("Amount to pay:", p3));
    l3->addWidget(payAmount_);
    l3->addLayout(methodRow);
    l3->addWidget(payMessage_);
    l3->addLayout(payRow);
    l3->addStretch(1);
    stack_->addWidget(p3);
    connect(payBtn, &QPushButton::clicked, this, [this]() { doPay(PayOutcome::Success); });
    connect(failBtn, &QPushButton::clicked, this, [this]() { doPay(PayOutcome::Failed); });
    connect(cancelBtn, &QPushButton::clicked, this, [this]() { reject(); });

    // ---- page 4: confirmation ----
    auto *p4 = new QWidget;
    doneLayout_ = new QVBoxLayout(p4);
    doneTitle_ = new QLabel("", p4);
    doneTitle_->setObjectName("okText");
    doneTitle_->setWordWrap(true);
    doneLayout_->addWidget(doneTitle_);
    doneLayout_->addStretch(1);
    stack_->addWidget(p4);

    // ---- buttons ----
    auto *buttons = new QHBoxLayout;
    back_ = ui::button("Back", this, true);
    next_ = ui::button("Next", this);
    close_ = ui::button("Close", this, true);
    buttons->addWidget(close_);
    buttons->addStretch(1);
    buttons->addWidget(back_);
    buttons->addWidget(next_);
    root->addLayout(buttons);
    connect(back_, &QPushButton::clicked, this, [this]() { onBack(); });
    connect(next_, &QPushButton::clicked, this, [this]() { onNext(); });
    connect(close_, &QPushButton::clicked, this, [this]() { reject(); });

    for (size_t i = 0; i < ticketTypes().size(); ++i) typeCombo_->addItem(ui::q(ticketTypes()[i]));
}

void RegistrationDialog::goTo(int page)
{
    stack_->setCurrentIndex(page);
    static const char *titles[] = {"Event details", "Step 1 of 3 - Your details", "Step 2 of 3 - Review and ticket type",
                                   "Step 3 of 3 - Payment (simulated)", "Registration complete"};
    stepTitle_->setText(titles[page]);
    back_->setVisible(page == PageForm || page == PageReview);
    next_->setVisible(page != PagePayment && page != PageDone);
    next_->setText(page == PageEvent ? "Register for this event" : (page == PageForm ? "Review" : "Continue to payment"));
    next_->setEnabled(page != PageEvent || ev_.seatsLeft > 0);
    close_->setText(page == PageDone ? "Done" : "Close");
}

void RegistrationDialog::showEventText()
{
    const Event &e = ev_.event;
    QString html = "<p style='font-size:18px'><b>" + esc(e.name) + "</b></p>" +
                   "<p><b>Category:</b> " + esc(ev_.info.category) + "<br>" +
                   "<b>Date:</b> " + esc(e.date) + "<br>" +
                   "<b>Venue:</b> " + esc(e.venue) + "</p>" +
                   "<p>" + (ev_.info.description.empty() ? QString("No description has been added yet.") : esc(ev_.info.description)) + "</p>" +
                   "<p><b>Ticket prices</b><br>";
    for (size_t i = 0; i < ticketTypes().size(); ++i)
        html += esc(ticketTypes()[i]) + ": " + priceText(Database::priceFor(e, ticketTypes()[i])).toHtmlEscaped() + "<br>";
    html += "</p>";
    eventText_->setText(html);
    if (ev_.seatsLeft == 0) {
        seatNote_->setObjectName("seatsOut");
        seatNote_->setText("This event is sold out.");
    } else {
        seatNote_->setObjectName(ev_.seatsLeft <= 10 ? "seatsLow" : "seatsOk");
        seatNote_->setText(QString("%1 of %2 seats are still available.").arg(ev_.seatsLeft).arg(e.capacity));
    }
    seatNote_->style()->unpolish(seatNote_);
    seatNote_->style()->polish(seatNote_);
}

void RegistrationDialog::fillReview()
{
    const Event &e = ev_.event;
    reviewText_->setText("<p><b>" + esc(e.name) + "</b><br>" + esc(e.date) + ", " + esc(e.venue) + "</p>" +
                         "<p><b>Name:</b> " + esc(d_.name) + "<br><b>Email:</b> " + esc(d_.email) +
                         "<br><b>Phone:</b> " + esc(d_.phone) + "<br><b>College:</b> " + esc(d_.college) + "</p>");
    updateReviewAmount();
}

void RegistrationDialog::updateReviewAmount()
{
    int32_t paise = 0;
    std::string err;
    if (svc_->amountFor(ev_.event.id, ui::s(typeCombo_->currentText()), paise, err)) reviewAmount_->setText(priceText(paise));
    else reviewAmount_->setText("-");
}

void RegistrationDialog::onBack()
{
    int page = stack_->currentIndex();
    if (page == PageForm) goTo(PageEvent);
    else if (page == PageReview) goTo(PageForm);
}

void RegistrationDialog::onNext()
{
    int page = stack_->currentIndex();
    if (page == PageEvent) {
        goTo(PageForm);
        name_->setFocus();
    } else if (page == PageForm) {
        d_.name = ui::s(name_->text().trimmed());
        d_.email = ui::s(email_->text().trimmed());
        d_.phone = ui::s(phone_->text().trimmed());
        d_.college = ui::s(college_->text().trimmed());
        std::string err = StudentService::validateDetails(d_);
        if (!err.empty()) {
            formError_->setText(ui::q(err));
            return;
        }
        formError_->clear();
        fillReview();
        goTo(PageReview);
    } else if (page == PageReview) {
        Registration r;
        std::string err;
        if (!svc_->beginRegistration(d_, ev_.event.id, ui::s(typeCombo_->currentText()), r, err)) {
            QMessageBox::warning(this, "EVARA", ui::q(err));
            svc_->eventView(ev_.event.id, ev_);                 // seats may have changed
            showEventText();
            return;
        }
        reg_ = r;
        created_ = true;
        payEvent_->setText(ui::q(ev_.event.name) + " - " + ui::q(r.ticketType) + " ticket");
        payAmount_->setText(priceText(r.amountPaise));
        payMessage_->clear();
        goTo(PagePayment);
    }
}

void RegistrationDialog::doPay(PayOutcome outcome)
{
    Payment pay;
    Registration updated;
    std::string err;
    std::string method = ui::s(methodCombo_->currentData().toString());
    if (!svc_->pay(reg_.participantId, reg_.id, method, outcome, pay, updated, err)) {
        QMessageBox::warning(this, "EVARA", ui::q(err));
        return;
    }
    if (outcome != PayOutcome::Success) {
        payMessage_->setText("Payment failed (simulated). Nothing was charged and no ticket was issued. "
                             "Your seat is still held as PENDING: try again or cancel.");
        return;
    }
    reg_ = updated;
    TicketView t;
    if (!svc_->ticket(reg_.participantId, reg_.id, t, err)) {
        QMessageBox::warning(this, "EVARA", ui::q(err));
        return;
    }
    done_ = true;
    doneTitle_->setText("Payment successful (simulated). Your registration is CONFIRMED.\n"
                        "Registration no. " + QString::number(reg_.id) + "   |   Ticket ID " + ui::q(reg_.ticketId));
    doneLayout_->insertWidget(1, makeTicketCard(t, this));
    goTo(PageDone);
}

bool RegistrationDialog::askPayLater()
{
    if (!created_ || done_) return true;
    QMessageBox box(this);
    box.setWindowTitle("Payment not completed");
    box.setText("Your registration is saved as PENDING and your seat is held, but you have no ticket until the payment is done.");
    QPushButton *later = box.addButton("Pay later", QMessageBox::AcceptRole);
    QPushButton *cancelReg = box.addButton("Cancel registration", QMessageBox::DestructiveRole);
    QPushButton *stay = box.addButton("Back to payment", QMessageBox::RejectRole);
    box.exec();
    (void)later;
    if (box.clickedButton() == stay) return false;
    std::string err;
    if (box.clickedButton() == cancelReg) {
        if (!svc_->cancel(reg_.participantId, reg_.id, err)) QMessageBox::warning(this, "EVARA", ui::q(err));
    } else {
        Payment p;
        Registration u;
        svc_->pay(reg_.participantId, reg_.id, ui::s(methodCombo_->currentData().toString()), PayOutcome::Cancelled, p, u, err);
    }
    return true;
}

void RegistrationDialog::reject()
{
    if (askPayLater()) QDialog::reject();
}
