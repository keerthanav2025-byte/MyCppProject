// admin_main.cpp - entry point of the ADMIN PORTAL (EVARA_Admin.exe).
// The program refuses to open unless the administrator password has been set up with
// EVARA_AdminSetup.exe and the correct password is entered.
#include <QApplication>
#include <QMessageBox>

#include "Auth.h"
#include "Database.h"
#include "UiHelpers.h"
#include "gui/AdminLogin.h"
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setStyleSheet(ui::styleSheet());

    std::string dataDir = ui::dataDirectory();
    evara::Database db(dataDir);
    std::string err;
    if (!db.open(err)) {
        QMessageBox::critical(nullptr, "EVARA Admin - cannot open data files",
                              QString::fromStdString(err) + "\n\nData folder:\n" + QString::fromStdString(dataDir));
        return 1;
    }

    evara::Auth auth(dataDir);
    if (!auth.isConfigured()) {
        QMessageBox::critical(nullptr, "EVARA Admin",
                              "The administrator account has not been set up on this computer.\n\n"
                              "Run EVARA_AdminSetup.exe once and choose a password.\n"
                              "(See README.md, section 'Administrator setup'.)");
        return 1;
    }

    AdminLoginDialog login(&auth);
    if (login.exec() != QDialog::Accepted) return 0;
    db.elevate(login.session());
    if (!db.isAdmin()) return 1;

    MainWindow w(&db);
    w.show();
    return a.exec();
}
