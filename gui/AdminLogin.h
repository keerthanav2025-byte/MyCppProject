// AdminLogin.h - the password dialog shown before the Admin Portal opens.
#pragma once

#include <QDialog>
#include <memory>

#include "Auth.h"

class QLabel;
class QLineEdit;

class AdminLoginDialog : public QDialog
{
public:
    explicit AdminLoginDialog(evara::Auth *auth, QWidget *parent = nullptr);
    std::shared_ptr<evara::AdminSession> session() const { return m_session; }

private:
    void tryLogin();

    evara::Auth *m_auth;
    QLineEdit *m_password;
    QLabel *m_message;
    std::shared_ptr<evara::AdminSession> m_session;
};
