// TicketWidget.h - the ticket card shown after payment and in "My Registrations".
#pragma once

#include <QDialog>

#include "StudentService.h"

QWidget *makeTicketCard(const evara::TicketView &t, QWidget *parent);

class TicketDialog : public QDialog
{
public:
    TicketDialog(const evara::TicketView &t, QWidget *parent = nullptr);
};
