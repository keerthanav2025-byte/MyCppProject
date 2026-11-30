// student_main.cpp - entry point of the STUDENT PORTAL (EVARA.exe).
// This program never asks for, accepts or checks an administrator password and contains no
// administrator pages. Its Database object is never elevated, so every administrator operation refuses to run.
#include <QApplication>
#include <QMessageBox>

#include "Database.h"
#include "StudentService.h"
#include "StudentWindow.h"
#include "UiHelpers.h"

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setStyleSheet(ui::studentStyleSheet());

    std::string dataDir = ui::dataDirectory();
    evara::Database db(dataDir);
    std::string err;
    if (!db.open(err)) {
        QMessageBox::critical(nullptr, "EVARA - cannot open data files",
                              QString::fromStdString(err) + "\n\nData folder:\n" + QString::fromStdString(dataDir));
        return 1;
    }
    evara::StudentService service(db);
    StudentWindow w(&service);
    w.show();
    return a.exec();
}
