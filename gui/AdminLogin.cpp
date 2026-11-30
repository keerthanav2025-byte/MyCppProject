#include "AdminLogin.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "UiHelpers.h"

AdminLoginDialog::AdminLoginDialog(evara::Auth *auth, QWidget *parent) : QDialog(parent), m_auth(auth)
{
    setWindowTitle("EVARA Administrator Login");
    setModal(true);
    setMinimumWidth(380);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->setContentsMargins(22, 20, 22, 20);
    auto *title = new QLabel("EVARA Admin Portal", this);
    title->setObjectName("pageTitle");
    auto *hint = new QLabel("Enter the administrator password.", this);
    m_password = new QLineEdit(this);
    m_password->setEchoMode(QLineEdit::Password);
    m_password->setPlaceholderText("Password");
    m_message = new QLabel("", this);
    m_message->setObjectName("errorText");
    m_message->setWordWrap(true);

    auto *buttons = new QHBoxLayout;
    QPushButton *login = ui::button("Log in", this);
    QPushButton *cancel = ui::button("Cancel", this, true);
    login->setDefault(true);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(login);

    layout->addWidget(title);
    layout->addWidget(hint);
    layout->addWidget(m_password);
    layout->addWidget(m_message);
    layout->addLayout(buttons);

    connect(login, &QPushButton::clicked, this, [this]() { tryLogin(); });
    connect(m_password, &QLineEdit::returnPressed, this, [this]() { tryLogin(); });
    connect(cancel, &QPushButton::clicked, this, [this]() { reject(); });
    setStyleSheet(ui::styleSheet() + "QLabel#errorText { color: #B91C1C; font-size: 12px; }");
}

void AdminLoginDialog::tryLogin()
{
    std::string msg;
    m_session = m_auth->login(m_password->text().toStdString(), msg);
    m_password->clear();
    if (m_session) {
        accept();
        return;
    }
    m_message->setText(QString::fromStdString(msg));
}
