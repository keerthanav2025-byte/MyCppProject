// StudentService.h - everything a student is allowed to do. No administrator rights are needed
// or granted. Every operation checks the data itself:
//   * only UPCOMING events are listed;
//   * a student can only see, pay for or cancel registrations that belong to the verified person;
//   * seats, duplicates and payment state are checked while the data files are locked, so two
//     programs can never both take the last seat.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "Database.h"
#include "Records.h"

namespace evara {

struct EventView {
    Event event;
    EventInfo info;
    int seatsTaken = 0;
    int seatsLeft = 0;
};

struct EventQuery {
    enum SortBy { ByDate, ByName, ByPrice };
    std::string text;                 // searched in name, venue and description
    std::string category;             // "" = all categories
    bool onlyAvailable = false;       // only events that still have seats
    SortBy sort = ByDate;
};

struct StudentDetails {
    std::string name, email, phone, college;
};

struct MyRegistration {
    Registration reg;
    Event event;
    std::string paymentText;          // "Paid", "Awaiting payment", "Refunded", ...
};

struct TicketView {
    Registration reg;
    Event event;
    EventInfo info;
    Participant person;
    std::string paymentReference;
    bool valid = false;               // true only for Confirmed registrations
};

enum class PayOutcome { Success, Failed, Cancelled };

class StudentService {
public:
    explicit StudentService(Database &db) : db_(db) {}

    // ---- discovery ----
    std::vector<EventView> browseEvents(const EventQuery &q);
    bool eventView(int32_t eventId, EventView &out);
    static std::vector<std::string> categories();

    // ---- registration ----
    static std::string validateDetails(const StudentDetails &d);          // "" when valid
    bool amountFor(int32_t eventId, const std::string &ticketType, int32_t &paise, std::string &err);
    // Creates a PENDING registration (the seat is held, no ticket exists yet).
    bool beginRegistration(const StudentDetails &d, int32_t eventId, const std::string &ticketType,
                           Registration &out, std::string &err);

    // ---- simulated payment ----
    // Success: payment recorded, registration Confirmed, ticket id issued.
    // Failed / Cancelled: the attempt is logged, the registration stays Pending, no ticket is issued.
    bool pay(int32_t participantId, int32_t registrationId, const std::string &method, PayOutcome outcome,
             Payment &payment, Registration &reg, std::string &err);

    // ---- "My registrations" (verification by email + phone number) ----
    bool verify(const std::string &email, const std::string &phone, int32_t &participantId, std::string &message);
    std::vector<MyRegistration> myRegistrations(int32_t participantId);
    bool myRegistration(int32_t participantId, int32_t registrationId, MyRegistration &out);
    bool ticket(int32_t participantId, int32_t registrationId, TicketView &out, std::string &err);
    bool cancel(int32_t participantId, int32_t registrationId, std::string &err);
    bool participantName(int32_t participantId, std::string &name);

private:
    bool ownRegistration(int32_t participantId, int32_t registrationId, Registration &r);
    std::string paymentText(const Registration &r);

    Database &db_;
    int failedVerifications_ = 0;
    int64_t lockedUntil_ = 0;
};

} // namespace evara
