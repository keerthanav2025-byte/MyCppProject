#include "StudentService.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <map>
#include <set>

namespace evara {

namespace {

bool containsText(const std::string &haystack, const std::string &needleLower)
{
    return toLower(haystack).find(needleLower) != std::string::npos;
}

struct EventViewLess {
    EventQuery::SortBy by;
    bool operator()(const EventView &a, const EventView &b) const
    {
        if (by == EventQuery::ByName) {
            std::string x = toLower(a.event.name), y = toLower(b.event.name);
            if (x != y) return x < y;
        } else if (by == EventQuery::ByPrice) {
            if (a.event.pricePaise != b.event.pricePaise) return a.event.pricePaise < b.event.pricePaise;
        } else if (a.event.date != b.event.date) {
            return a.event.date < b.event.date;
        }
        return a.event.id < b.event.id;
    }
};

} // namespace

std::vector<std::string> StudentService::categories()
{
    return eventCategories();
}

// ---------------------------------------------------------------- discovery
std::vector<EventView> StudentService::browseEvents(const EventQuery &q)
{
    db_.refreshFromDisk();
    std::string today = todayIso();

    // category filter through the SECONDARY INDEX of eventinfo.dat
    std::set<int32_t> inCategory;
    bool filterCategory = !q.category.empty();
    if (filterCategory) {
        std::vector<int32_t> ids = db_.eventInfo.secondary().findPrefix(toLower(q.category));
        inCategory.insert(ids.begin(), ids.end());
    }

    // seats taken per event: one sequential pass over registrations.dat
    std::map<int32_t, int> taken;
    std::vector<Registration> regs = db_.registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i)
        if (regs[i].status != "Cancelled") ++taken[regs[i].eventId];

    std::string needle = toLower(q.text);
    std::vector<EventView> out;
    std::vector<Event> evs = db_.events.inKeyOrder();
    for (size_t i = 0; i < evs.size(); ++i) {
        const Event &e = evs[i];
        if (e.date < today) continue;                                   // past events are not offered
        EventView v;
        v.event = e;
        v.info = db_.infoFor(e.id);
        if (filterCategory) {
            bool match = inCategory.count(e.id) > 0 || (q.category == "General" && !db_.eventInfo.exists(e.id));
            if (!match) continue;
        }
        v.seatsTaken = taken[e.id];
        v.seatsLeft = std::max(0, e.capacity - v.seatsTaken);
        if (q.onlyAvailable && v.seatsLeft == 0) continue;
        if (!needle.empty() && !containsText(e.name, needle) && !containsText(e.venue, needle) &&
            !containsText(v.info.description, needle))
            continue;
        out.push_back(v);
    }
    SortStats st;
    heapSort(out, EventViewLess{q.sort}, st);                           // Heap Sort orders the list shown to the student
    return out;
}

bool StudentService::eventView(int32_t eventId, EventView &out)
{
    db_.refreshFromDisk();
    Event e;
    if (!db_.events.get(eventId, e)) return false;
    out.event = e;
    out.info = db_.infoFor(eventId);
    out.seatsTaken = db_.seatsTaken(eventId);
    out.seatsLeft = std::max(0, e.capacity - out.seatsTaken);
    return true;
}

// ------------------------------------------------------------- registration
std::string StudentService::validateDetails(const StudentDetails &d)
{
    Participant p;
    p.name = d.name;
    p.email = d.email;
    p.phone = d.phone;
    p.college = d.college;
    std::string err = ParticipantTraits::validate(p);
    if (err.empty() && d.college.empty()) err = "College is required.";
    return err;
}

bool StudentService::amountFor(int32_t eventId, const std::string &ticketType, int32_t &paise, std::string &err)
{
    Event e;
    if (!db_.events.get(eventId, e)) { err = "This event no longer exists."; return false; }
    Registration probe;
    probe.participantId = 1; probe.eventId = eventId; probe.ticketType = ticketType; probe.status = "Pending";
    err = RegistrationTraits::validate(probe);
    if (!err.empty()) return false;
    paise = Database::priceFor(e, ticketType);
    return true;
}

bool StudentService::beginRegistration(const StudentDetails &d, int32_t eventId, const std::string &ticketType,
                                       Registration &out, std::string &err)
{
    err = validateDetails(d);
    if (!err.empty()) return false;
    Database::WriteGuard guard(db_, err);                                // locks the files and re-reads changes
    if (!guard.ok()) return false;

    Event ev;
    if (!db_.events.get(eventId, ev)) { err = "This event no longer exists."; return false; }
    if (ev.date < todayIso()) { err = "Registration for this event has closed (the event date has passed)."; return false; }
    Registration probe;
    probe.participantId = 1; probe.eventId = eventId; probe.ticketType = ticketType; probe.status = "Pending";
    err = RegistrationTraits::validate(probe);
    if (!err.empty()) return false;

    int32_t pid = 0;
    bool known = db_.findParticipantByEmail(d.email, pid);
    if (known) {
        Participant existing;
        if (!db_.participants.get(pid, existing) || existing.phone != d.phone) {
            err = "This email is already registered with a different phone number. Use the phone number you registered with.";
            return false;
        }
    }
    // duplicate and capacity checks (while the files are locked)
    int32_t checkPid = known ? pid : -1;
    if (!db_.checkRegistrationAllowed(checkPid, ev, "Pending", err)) {
        if (err.find("already has") != std::string::npos)
            err = "You already have a registration for this event. Open 'My Registrations' to view it.";
        else if (err.find("full") != std::string::npos)
            err = "Sorry, this event is sold out.";
        return false;
    }
    if (!known) {
        Participant p;
        p.name = d.name; p.email = d.email; p.phone = d.phone; p.college = d.college;
        if (!db_.participants.add(p, err)) return false;
        db_.emailIndex_[toLower(p.email)] = p.id;
        pid = p.id;
    }
    if (!db_.createRegistration(ev, pid, ticketType, "Pending", "UPI-SIM", out, err)) return false;
    db_.log("Student registration #" + std::to_string(out.id) + " created (Pending) for event #" + std::to_string(ev.id));
    return true;
}

// -------------------------------------------------------------- payment
bool StudentService::ownRegistration(int32_t participantId, int32_t registrationId, Registration &r)
{
    return db_.registrations.get(registrationId, r) && r.participantId == participantId;
}

bool StudentService::pay(int32_t participantId, int32_t registrationId, const std::string &method, PayOutcome outcome,
                         Payment &payment, Registration &reg, std::string &err)
{
    if (method != "UPI-SIM" && method != "CARD-SIM" && method != "NETBANK-SIM") {
        err = "Unknown payment method.";
        return false;
    }
    Database::WriteGuard guard(db_, err);
    if (!guard.ok()) return false;
    if (!ownRegistration(participantId, registrationId, reg)) { err = "Registration not found."; return false; }
    if (reg.status == "Confirmed") { err = "This registration is already paid and confirmed."; return false; }
    if (reg.status == "Cancelled") { err = "This registration was cancelled. Please register again."; return false; }
    Event ev;
    if (!db_.events.get(reg.eventId, ev)) { err = "This event no longer exists."; return false; }

    if (outcome != PayOutcome::Success) {                       // failure or cancellation: log it, nothing else changes
        const char *status = outcome == PayOutcome::Failed ? "Failed" : "Cancelled";
        if (!db_.addPayment(reg.id, reg.amountPaise, method, status, "SIM-", payment, err)) return false;
        db_.log(std::string("Simulated payment ") + status + " for registration #" + std::to_string(reg.id));
        return true;
    }
    if (!db_.addPayment(reg.id, reg.amountPaise, method, "Success", "SIM-", payment, err)) return false;
    reg.status = "Confirmed";
    reg.ticketId = makeTicketId(reg.eventId, reg.id);
    if (!db_.registrations.update(reg, err)) return false;
    db_.log("Simulated payment " + payment.reference + " succeeded: ticket " + reg.ticketId + " issued");
    return true;
}

// -------------------------------------------------------- my registrations
bool StudentService::verify(const std::string &email, const std::string &phone, int32_t &participantId, std::string &message)
{
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    if (now < lockedUntil_) {
        message = "Too many wrong attempts. Please wait " + std::to_string(lockedUntil_ - now) + " seconds.";
        return false;
    }
    db_.refreshFromDisk();
    int32_t pid = 0;
    Participant p;
    if (db_.findParticipantByEmail(email, pid) && db_.participants.get(pid, p) && p.phone == phone) {
        failedVerifications_ = 0;
        participantId = pid;
        return true;
    }
    if (++failedVerifications_ >= 5) {
        lockedUntil_ = now + 30;
        failedVerifications_ = 0;
    }
    message = "The email and phone number do not match a registration.";
    return false;
}

std::string StudentService::paymentText(const Registration &r)
{
    if (r.status == "Pending") return "Awaiting payment";
    Registration probe;
    probe.eventId = 0;
    char key[16];
    std::snprintf(key, sizeof(key), "%08d", r.id);
    std::vector<int32_t> ids = db_.payments.secondary().findPrefix(key);
    bool paid = false, refunded = false;
    for (size_t i = 0; i < ids.size(); ++i) {
        Payment p;
        if (!db_.payments.get(ids[i], p)) continue;
        if (p.status == "Success") paid = true;
        if (p.status == "Refunded") refunded = true;
    }
    if (r.status == "Cancelled") return refunded ? "Refunded (simulated)" : "Not charged";
    return paid ? "Paid" : "Paid (earlier record)";
}

std::vector<MyRegistration> StudentService::myRegistrations(int32_t participantId)
{
    db_.refreshFromDisk();
    std::vector<MyRegistration> out;
    std::vector<Registration> regs = db_.registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i) {
        if (regs[i].participantId != participantId) continue;
        MyRegistration m;
        m.reg = regs[i];
        if (!db_.events.get(regs[i].eventId, m.event)) m.event.name = "(event removed)";
        m.paymentText = paymentText(regs[i]);
        out.push_back(m);
    }
    return out;
}

bool StudentService::myRegistration(int32_t participantId, int32_t registrationId, MyRegistration &out)
{
    db_.refreshFromDisk();
    if (!ownRegistration(participantId, registrationId, out.reg)) return false;
    if (!db_.events.get(out.reg.eventId, out.event)) out.event.name = "(event removed)";
    out.paymentText = paymentText(out.reg);
    return true;
}

bool StudentService::ticket(int32_t participantId, int32_t registrationId, TicketView &out, std::string &err)
{
    db_.refreshFromDisk();
    if (!ownRegistration(participantId, registrationId, out.reg)) { err = "Registration not found."; return false; }
    if (out.reg.status != "Confirmed" || out.reg.ticketId.empty()) {
        err = out.reg.status == "Pending" ? "No ticket yet: the payment has not been completed."
                                          : "This registration is cancelled, so its ticket is void.";
        return false;
    }
    if (!db_.events.get(out.reg.eventId, out.event)) { err = "This event no longer exists."; return false; }
    out.info = db_.infoFor(out.reg.eventId);
    db_.participants.get(participantId, out.person);
    char key[16];
    std::snprintf(key, sizeof(key), "%08d", out.reg.id);
    std::vector<int32_t> ids = db_.payments.secondary().findPrefix(key);
    for (size_t i = 0; i < ids.size(); ++i) {
        Payment p;
        if (db_.payments.get(ids[i], p) && p.status == "Success") out.paymentReference = p.reference;
    }
    out.valid = true;
    return true;
}

bool StudentService::cancel(int32_t participantId, int32_t registrationId, std::string &err)
{
    Database::WriteGuard guard(db_, err);
    if (!guard.ok()) return false;
    Registration r;
    if (!ownRegistration(participantId, registrationId, r)) { err = "Registration not found."; return false; }
    if (r.status == "Cancelled") { err = "This registration is already cancelled."; return false; }
    Event ev;
    if (db_.events.get(r.eventId, ev) && ev.date < todayIso()) {
        err = "The event date has passed, so this registration can no longer be cancelled online.";
        return false;
    }
    bool wasPaid = r.status == "Confirmed";
    r.status = "Cancelled";                                      // seat is free again, ticket is void
    if (!db_.registrations.update(r, err)) return false;
    if (wasPaid) {
        Payment p;
        std::string ignore;
        db_.addPayment(r.id, r.amountPaise, "UPI-SIM", "Refunded", "REF-", p, ignore);   // simulated refund entry
    }
    db_.log("Student cancelled registration #" + std::to_string(r.id));
    return true;
}

bool StudentService::participantName(int32_t participantId, std::string &name)
{
    Participant p;
    if (!db_.participants.get(participantId, p)) return false;
    name = p.name;
    return true;
}

} // namespace evara
