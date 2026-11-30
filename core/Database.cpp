#include "Database.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>

namespace evara {

// ------------------------------------------------------------------ tables
std::string entityName(Entity e)
{
    return e == Entity::Events ? "Events" : (e == Entity::Participants ? "Participants" : "Registrations");
}

std::string entityFileName(Entity e)
{
    return e == Entity::Events ? "events.dat" : (e == Entity::Participants ? "participants.dat" : "registrations.dat");
}

Table emptyTable(Entity e)
{
    Table t;
    if (e == Entity::Events)
        t.cols = {{"ID", true}, {"Name", false}, {"Date", false}, {"Venue", false}, {"Capacity", true}, {"Price (Rs)", true}};
    else if (e == Entity::Participants)
        t.cols = {{"ID", true}, {"Name", false}, {"Email", false}, {"Phone", false}, {"College", false}};
    else
        t.cols = {{"Reg ID", true}, {"Participant ID", true}, {"Event ID", true}, {"Ticket Type", false},
                  {"Amount (Rs)", true}, {"Status", false}, {"Ticket ID", false}};
    return t;
}

std::vector<std::string> toRow(const Event &r)
{
    return {std::to_string(r.id), r.name, r.date, r.venue, std::to_string(r.capacity), formatRupees(r.pricePaise)};
}
std::vector<std::string> toRow(const Participant &r)
{
    return {std::to_string(r.id), r.name, r.email, r.phone, r.college};
}
std::vector<std::string> toRow(const Registration &r)
{
    return {std::to_string(r.id), std::to_string(r.participantId), std::to_string(r.eventId), r.ticketType,
            formatRupees(r.amountPaise), r.status, r.ticketId};
}

template <class V>
static Table fill(Entity e, const V &records)
{
    Table t = emptyTable(e);
    for (size_t i = 0; i < records.size(); ++i) t.rows.push_back(toRow(records[i]));
    return t;
}

// ---------------------------------------------------------------- Database
Database::Database(const std::string &dataDir)
    : dir_(dataDir),
      evFile_(dataDir + "/events.dat", "EVEV", EVENT_RECORD_SIZE),
      paFile_(dataDir + "/participants.dat", "EVPA"),
      rgFile_(dataDir + "/registrations.dat", "EVRG", REGISTRATION_RECORD_SIZE),
      eiFile_(dataDir + "/eventinfo.dat", "EVEI"),
      pyFile_(dataDir + "/payments.dat", "EVPY", PAYMENT_RECORD_SIZE),
      lock_(dataDir),
      events(evFile_), participants(paFile_), registrations(rgFile_), eventInfo(eiFile_), payments(pyFile_)
{
}

bool Database::open(std::string &err)
{
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    if (ec) {
        err = "Cannot create the data folder '" + dir_ + "': " + ec.message();
        return false;
    }
    std::string msg;
    if (!events.open(dir_ + "/events", msg)) { err = msg; return false; }
    openNotes.push_back("events: " + msg);
    if (!participants.open(dir_ + "/participants", msg)) { err = msg; return false; }
    openNotes.push_back("participants: " + msg);
    if (!registrations.open(dir_ + "/registrations", msg)) { err = msg; return false; }
    openNotes.push_back("registrations: " + msg);
    if (!eventInfo.open(dir_ + "/eventinfo", msg)) { err = msg; return false; }
    openNotes.push_back("eventinfo: " + msg);
    if (!payments.open(dir_ + "/payments", msg)) { err = msg; return false; }
    openNotes.push_back("payments: " + msg);
    rebuildEmailIndex();

    std::ifstream in(dir_ + "/activity.log");
    std::string line;
    while (std::getline(in, line))
        if (!line.empty()) activity_.push_back(line);
    if (activity_.size() > 100) activity_.erase(activity_.begin(), activity_.end() - 100);
    return true;
}

void Database::elevate(const std::shared_ptr<AdminSession> &session)
{
    if (session && session->valid()) {
        admin_ = true;
        log("Administrator logged in");
    }
}

bool Database::requireAdmin(std::string &err)
{
    if (admin_) return true;
    err = "Not authorized: this operation needs administrator login.";
    return false;
}

void Database::refreshFromDisk()
{
    events.syncIfChanged();
    bool people = participants.syncIfChanged();
    registrations.syncIfChanged();
    eventInfo.syncIfChanged();
    payments.syncIfChanged();
    if (people) rebuildEmailIndex();
}

void Database::rebuildEmailIndex()
{
    emailIndex_.clear();
    std::vector<Participant> all = participants.scanAll();
    for (size_t i = 0; i < all.size(); ++i) emailIndex_.insert(std::make_pair(toLower(all[i].email), all[i].id));
}

bool Database::findParticipantByEmail(const std::string &email, int32_t &id) const
{
    std::map<std::string, int32_t>::const_iterator it = emailIndex_.find(toLower(email));
    if (it == emailIndex_.end()) return false;
    id = it->second;
    return true;
}

void Database::log(const std::string &text)
{
    char ts[32];
    std::time_t now = std::time(nullptr);
    std::tm *lt = std::localtime(&now);
    std::strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", lt);
    std::string line = std::string(ts) + "  " + text;
    activity_.push_back(line);
    if (activity_.size() > 100) activity_.erase(activity_.begin());
    std::ofstream o(dir_ + "/activity.log", std::ios::app);
    if (o) o << line << "\n";
}

std::vector<std::string> Database::recentActivity(size_t n) const
{
    std::vector<std::string> v;
    if (!admin_) return v;
    size_t start = activity_.size() > n ? activity_.size() - n : 0;
    for (size_t i = activity_.size(); i-- > start;) v.push_back(activity_[i]);     // newest first
    return v;
}

void Database::noteResult(const std::string &operation, const std::string &text)
{
    for (size_t i = 0; i < results_.size(); ++i)
        if (results_[i].first == operation) {
            results_[i].second = text;
            return;
        }
    results_.push_back(std::make_pair(operation, text));
}

const std::vector<std::pair<std::string, std::string>> &Database::results() const
{
    static const std::vector<std::pair<std::string, std::string>> none;
    return admin_ ? results_ : none;
}

EventInfo Database::infoFor(int32_t eventId)
{
    EventInfo info;
    if (!eventInfo.get(eventId, info)) {
        info = EventInfo();
        info.id = eventId;
        info.category = "General";
    }
    return info;
}

int32_t Database::priceFor(const Event &e, const std::string &ticketType)
{
    if (ticketType == "VIP") return e.pricePaise * 2;
    if (ticketType == "Student") return e.pricePaise / 2;
    return e.pricePaise;
}

int Database::seatsTaken(int32_t eventId)
{
    Registration probe;
    probe.eventId = eventId;
    std::vector<int32_t> ids = registrations.secondary().findPrefix(RegistrationTraits::secondaryKey(probe));
    int n = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        Registration r;
        if (registrations.get(ids[i], r) && r.status != "Cancelled") ++n;
    }
    return n;
}

// ------------------------------------------------------------------ events
bool Database::addEvent(Event &e, const EventInfo &infoIn, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    e.id = 0;
    EventInfo info = infoIn;
    info.id = 1;                                         // placeholder so that validation can run first
    err = EventInfoTraits::validate(info);
    if (!err.empty()) return false;
    if (!events.add(e, err)) return false;
    info.id = e.id;
    if (!eventInfo.add(info, err)) {                     // keep both files consistent
        std::string ignore;
        events.remove(e.id, ignore);
        return false;
    }
    log("Event added: #" + std::to_string(e.id) + " " + e.name);
    return true;
}

bool Database::addEvent(Event &e, std::string &err)
{
    EventInfo info;
    info.category = "General";
    return addEvent(e, info, err);
}

bool Database::updateEvent(const Event &e, const EventInfo &infoIn, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    EventInfo info = infoIn;
    info.id = e.id;
    err = EventInfoTraits::validate(info);
    if (!err.empty()) return false;
    Event old;
    if (!events.get(e.id, old)) { err = "Record not found: ID " + std::to_string(e.id) + "."; return false; }
    if (e.capacity < seatsTaken(e.id)) {
        err = "Capacity cannot be lower than the " + std::to_string(seatsTaken(e.id)) + " seats already taken.";
        return false;
    }
    if (!events.update(e, err)) return false;
    bool ok = eventInfo.exists(e.id) ? eventInfo.update(info, err) : eventInfo.add(info, err);
    if (!ok) return false;
    log("Event updated: #" + std::to_string(e.id) + " " + e.name);
    return true;
}

bool Database::updateEvent(const Event &e, std::string &err)
{
    return updateEvent(e, infoFor(e.id), err);
}

bool Database::deleteEvent(int32_t id, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    Registration probe;
    probe.eventId = id;
    size_t refs = registrations.secondary().findPrefix(RegistrationTraits::secondaryKey(probe)).size();
    if (refs > 0) {
        err = "This event has " + std::to_string(refs) + " registration(s). Delete those registrations first.";
        return false;
    }
    if (!events.remove(id, err)) return false;
    if (eventInfo.exists(id)) {
        std::string ignore;
        eventInfo.remove(id, ignore);
    }
    log("Event deleted: #" + std::to_string(id));
    return true;
}

// ------------------------------------------------------------ participants
bool Database::addParticipant(Participant &p, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    p.id = 0;
    int32_t existing;
    if (findParticipantByEmail(p.email, existing)) {
        err = "A participant with this email already exists (ID " + std::to_string(existing) + ").";
        return false;
    }
    if (!participants.add(p, err)) return false;
    emailIndex_[toLower(p.email)] = p.id;
    log("Participant added: #" + std::to_string(p.id) + " " + p.name);
    return true;
}

bool Database::updateParticipant(const Participant &p, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    Participant old;
    if (!participants.get(p.id, old)) { err = "Record not found: ID " + std::to_string(p.id) + "."; return false; }
    int32_t other;
    if (findParticipantByEmail(p.email, other) && other != p.id) {
        err = "Another participant already uses this email (ID " + std::to_string(other) + ").";
        return false;
    }
    if (!participants.update(p, err)) return false;
    emailIndex_.erase(toLower(old.email));
    emailIndex_[toLower(p.email)] = p.id;
    log("Participant updated: #" + std::to_string(p.id) + " " + p.name);
    return true;
}

bool Database::deleteParticipant(int32_t id, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    std::vector<Registration> regs = registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i)
        if (regs[i].participantId == id) {
            err = "This participant has registrations. Delete those registrations first.";
            return false;
        }
    Participant old;
    bool had = participants.get(id, old);
    if (!participants.remove(id, err)) return false;
    if (had) emailIndex_.erase(toLower(old.email));
    log("Participant deleted: #" + std::to_string(id));
    return true;
}

// ---------------------------------------------------- registrations / tickets
bool Database::addPayment(int32_t registrationId, int32_t amountPaise, const std::string &method,
                          const std::string &status, const std::string &referencePrefix, Payment &out, std::string &err)
{
    out = Payment();
    out.registrationId = registrationId;
    out.amountPaise = amountPaise;
    out.method = method;
    out.status = status;
    out.timestamp = nowSeconds();
    out.id = static_cast<int32_t>(payments.file().takeNextId());
    char ref[24];
    std::snprintf(ref, sizeof(ref), "%s%08d", referencePrefix.c_str(), out.id);
    out.reference = ref;
    return payments.add(out, err);
}

bool Database::createRegistration(const Event &ev, int32_t pid, const std::string &type, const std::string &status,
                                  const std::string &payMethod, Registration &out, std::string &err)
{
    out = Registration();
    out.participantId = pid;
    out.eventId = ev.id;
    out.ticketType = type;
    out.status = status;
    out.amountPaise = priceFor(ev, type);
    out.id = static_cast<int32_t>(registrations.file().takeNextId());       // id first: the ticket id contains it
    if (status == "Confirmed") out.ticketId = makeTicketId(ev.id, out.id);  // a ticket exists only when paid
    if (!registrations.add(out, err)) return false;
    if (status == "Confirmed") {
        Payment p;
        if (!addPayment(out.id, out.amountPaise, payMethod, "Success", payMethod == "OFFLINE" ? "OFF-" : "SMP-", p, err)) {
            std::string ignore;
            registrations.remove(out.id, ignore);                           // never leave a Confirmed ticket without payment
            return false;
        }
    }
    return true;
}

bool Database::checkRegistrationAllowed(int32_t pid, const Event &ev, const std::string &status, std::string &err)
{
    if (status == "Cancelled") return true;
    Registration probe;
    probe.eventId = ev.id;
    std::vector<int32_t> ids = registrations.secondary().findPrefix(RegistrationTraits::secondaryKey(probe));
    int seats = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        Registration r;
        if (!registrations.get(ids[i], r) || r.status == "Cancelled") continue;
        ++seats;
        if (r.participantId == pid) {
            err = "This participant already has a " + r.status + " registration for this event.";
            return false;
        }
    }
    if (seats >= ev.capacity) {
        err = "The event is full (capacity " + std::to_string(ev.capacity) + ").";
        return false;
    }
    return true;
}

bool Database::registerParticipant(int32_t pid, int32_t eid, const std::string &type, const std::string &status,
                                   Registration &out, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    Participant p;
    Event ev;
    if (!participants.get(pid, p)) { err = "Participant ID " + std::to_string(pid) + " does not exist."; return false; }
    if (!events.get(eid, ev)) { err = "Event ID " + std::to_string(eid) + " does not exist."; return false; }
    Registration probe;
    probe.participantId = pid; probe.eventId = eid; probe.ticketType = type; probe.status = status;
    err = RegistrationTraits::validate(probe);
    if (!err.empty()) return false;
    if (!checkRegistrationAllowed(pid, ev, status, err)) return false;
    if (!createRegistration(ev, pid, type, status, "OFFLINE", out, err)) return false;
    log("Registration " + (out.ticketId.empty() ? "#" + std::to_string(out.id) : out.ticketId) + " (" + status + "): " +
        p.name + " -> " + ev.name + " (" + type + ")");
    return true;
}

bool Database::setRegistrationStatus(int32_t id, const std::string &status, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    Registration r;
    if (!registrations.get(id, r)) { err = "Registration not found."; return false; }
    if (status == r.status) return true;
    if (status == "Confirmed" && r.status == "Pending") {
        Payment p;
        r.status = "Confirmed";
        r.ticketId = makeTicketId(r.eventId, r.id);
        if (!addPayment(r.id, r.amountPaise, "OFFLINE", "Success", "OFF-", p, err)) return false;
        if (!registrations.update(r, err)) return false;
        log("Registration " + r.ticketId + " confirmed (offline payment " + p.reference + ")");
        return true;
    }
    if (status == "Cancelled" && (r.status == "Pending" || r.status == "Confirmed")) {
        bool wasPaid = r.status == "Confirmed";
        r.status = "Cancelled";
        if (!registrations.update(r, err)) return false;
        if (wasPaid) {
            Payment p;
            addPayment(r.id, r.amountPaise, "OFFLINE", "Refunded", "REF-", p, err);   // simulated refund entry
        }
        log("Registration #" + std::to_string(r.id) + " cancelled by administrator");
        return true;
    }
    err = "A " + r.status + " registration cannot be changed to " + status +
          ". Cancelled registrations stay cancelled; create a new registration instead.";
    return false;
}

bool Database::deleteRegistration(int32_t id, std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    if (!registrations.remove(id, err)) return false;
    log("Registration deleted: #" + std::to_string(id));
    return true;
}

// ------------------------------------------------------------------ tables
Table Database::table(Entity e, bool inKeyOrder)
{
    if (!admin_) return emptyTable(e);
    refreshFromDisk();
    if (e == Entity::Events) return fill(e, inKeyOrder ? events.inKeyOrder() : events.scanAll());
    if (e == Entity::Participants) return fill(e, inKeyOrder ? participants.inKeyOrder() : participants.scanAll());
    return fill(e, inKeyOrder ? registrations.inKeyOrder() : registrations.scanAll());
}

// ------------------------------------------------------------ file access
namespace {

template <class Store>
AccessResult sequentialImpl(Store &st, Entity e, size_t maxRows)
{
    AccessResult res;
    res.table.cols.push_back({"Offset", true});
    Table base = emptyTable(e);
    res.table.cols.insert(res.table.cols.end(), base.cols.begin(), base.cols.end());

    uint64_t reads0 = st.file().readCalls;
    uint64_t deleted = 0;
    auto all = st.scanWithOffsets(deleted);
    for (size_t i = 0; i < all.size() && i < maxRows; ++i) {
        std::vector<std::string> row(1, std::to_string(all[i].first));
        std::vector<std::string> cells = toRow(all[i].second);
        row.insert(row.end(), cells.begin(), cells.end());
        res.table.rows.push_back(row);
    }
    res.ok = true;
    res.details.push_back("Method: SEQUENTIAL access - the file is read from the first record to the last, in the order stored.");
    res.details.push_back("File: " + entityFileName(e));
    res.details.push_back("Records read (active): " + std::to_string(all.size()) + ", deleted records skipped: " + std::to_string(deleted));
    res.details.push_back("Read requests sent to the file: " + std::to_string(st.file().readCalls - reads0) + " (one per record)");
    if (all.size() > maxRows) res.details.push_back("Showing the first " + std::to_string(maxRows) + " records only.");
    return res;
}

template <class Traits>
AccessResult rrnImpl(FixedRecordFile &f, Entity e, int64_t rrn)
{
    AccessResult res;
    res.table = emptyTable(e);
    if (rrn < 0 || rrn >= f.slotCount()) {
        res.message = "RRN " + std::to_string(rrn) + " is outside the file (it has " + std::to_string(f.slotCount()) + " record slots, numbered from 0).";
        return res;
    }
    int64_t off = f.offsetOfRrn(rrn);
    uint64_t reads0 = f.readCalls;
    Bytes b;
    if (!f.read(off, b)) { res.message = "Could not read the record slot."; return res; }
    res.details.push_back("Method: DIRECT (random) access by relative record number (RRN) - no index, no scanning.");
    res.details.push_back("Byte offset = header (16) + RRN x record size = 16 + " + std::to_string(rrn) + " x " +
                          std::to_string(f.recordSize()) + " = " + std::to_string(off));
    res.details.push_back("Read requests sent to the file: " + std::to_string(f.readCalls - reads0));
    typename Traits::Rec r;
    if (b[0] != 1 || !Traits::fromBytes(b, r)) {
        res.message = "Slot " + std::to_string(rrn) + " holds a deleted record (status flag 0).";
        return res;
    }
    res.table.rows.push_back(toRow(r));
    res.ok = true;
    return res;
}

template <class Store>
AccessResult byIdImpl(Store &st, Entity e, int32_t id)
{
    AccessResult res;
    res.table = emptyTable(e);
    int cmp = 0;
    int64_t off = 0;
    uint64_t reads0 = st.file().readCalls;
    if (!st.primary().find(id, off, &cmp)) {
        res.message = "ID " + std::to_string(id) + " not found in the primary index (" + std::to_string(cmp) + " comparisons).";
        return res;
    }
    typename Store::Rec r;
    if (!st.readRecordAt(off, r)) { res.message = "Index points to an unreadable record."; return res; }
    res.table.rows.push_back(toRow(r));
    res.ok = true;
    res.details.push_back("Method: DIRECT access through the PRIMARY INDEX (binary search on the sorted index).");
    res.details.push_back("Index entries: " + std::to_string(st.primary().size()) + ", comparisons made: " + std::to_string(cmp));
    res.details.push_back("Offset found in index: " + std::to_string(off) + " -> the file is read at that byte position");
    res.details.push_back("Read requests sent to the data file: " + std::to_string(st.file().readCalls - reads0));
    return res;
}

template <class Store>
AccessResult indexedSeqImpl(Store &st, Entity e, int32_t startKey, size_t count)
{
    AccessResult res;
    res.table = emptyTable(e);
    int cmp = 0;
    size_t pos = st.primary().lowerBound(startKey, &cmp);
    uint64_t reads0 = st.file().readCalls;
    size_t n = 0;
    for (; pos < st.primary().size() && n < count; ++pos, ++n) {
        typename Store::Rec r;
        if (st.readRecordAt(st.primary().entries()[pos].loc, r)) res.table.rows.push_back(toRow(r));
    }
    res.ok = true;
    res.details.push_back("Method: INDEXED SEQUENTIAL access - the index finds the start key, then records are read one after another in KEY order.");
    res.details.push_back("Start key " + std::to_string(startKey) + ": index positioned by binary search in " + std::to_string(cmp) + " comparisons");
    res.details.push_back("Records returned: " + std::to_string(res.table.rows.size()) + " (the data file itself is stored in insertion order)");
    res.details.push_back("Read requests sent to the data file: " + std::to_string(st.file().readCalls - reads0));
    if (res.table.rows.empty()) res.details.push_back("No record has a key >= " + std::to_string(startKey) + ".");
    return res;
}

} // namespace

AccessResult Database::sequentialAccess(Entity e, size_t maxRows)
{
    AccessResult denied;
    denied.message = "Not authorized: administrator login required.";
    if (!admin_) return denied;
    refreshFromDisk();
    if (e == Entity::Events) return sequentialImpl(events, e, maxRows);
    if (e == Entity::Participants) return sequentialImpl(participants, e, maxRows);
    return sequentialImpl(registrations, e, maxRows);
}

AccessResult Database::directByRrn(Entity e, int64_t rrn)
{
    AccessResult r;
    if (!admin_) { r.message = "Not authorized: administrator login required."; return r; }
    refreshFromDisk();
    if (e == Entity::Events) return rrnImpl<EventTraits>(evFile_, e, rrn);
    if (e == Entity::Registrations) return rrnImpl<RegistrationTraits>(rgFile_, e, rrn);
    r.message = "Participants use VARIABLE-length records, so a record number cannot be turned into a byte offset. Use 'By ID (primary index)' instead.";
    return r;
}

AccessResult Database::directById(Entity e, int32_t id)
{
    AccessResult r;
    if (!admin_) { r.message = "Not authorized: administrator login required."; return r; }
    refreshFromDisk();
    if (e == Entity::Events) return byIdImpl(events, e, id);
    if (e == Entity::Participants) return byIdImpl(participants, e, id);
    return byIdImpl(registrations, e, id);
}

AccessResult Database::indexedSequential(Entity e, int32_t startKey, size_t count)
{
    AccessResult r;
    if (!admin_) { r.message = "Not authorized: administrator login required."; return r; }
    refreshFromDisk();
    if (e == Entity::Events) return indexedSeqImpl(events, e, startKey, count);
    if (e == Entity::Participants) return indexedSeqImpl(participants, e, startKey, count);
    return indexedSeqImpl(registrations, e, startKey, count);
}

// -------------------------------------------------------------- maintenance
static int64_t sizeOf(const std::string &path)
{
    std::error_code ec;
    auto s = std::filesystem::file_size(path, ec);
    return ec ? 0 : static_cast<int64_t>(s);
}

template <class Store>
static FileStat statFor(Store &st, const std::string &dir, const std::string &base, const std::string &kind, const std::string &recSize)
{
    FileStat f;
    f.file = base + ".dat";
    f.kind = kind;
    f.recordSize = recSize;
    st.slotStats(f.slotTotal, f.deleted);
    f.active = static_cast<int64_t>(st.count());
    f.bytes = st.file().fileSize();
    f.indexBytes = sizeOf(dir + "/" + base + ".pidx") + sizeOf(dir + "/" + base + ".sidx");
    return f;
}

std::vector<FileStat> Database::fileStats()
{
    std::vector<FileStat> v;
    if (!admin_) return v;
    refreshFromDisk();
    v.push_back(statFor(events, dir_, "events", "Fixed-length", std::to_string(EVENT_RECORD_SIZE) + " bytes"));
    v.push_back(statFor(participants, dir_, "participants", "Variable-length", "variable"));
    v.push_back(statFor(registrations, dir_, "registrations", "Fixed-length", std::to_string(REGISTRATION_RECORD_SIZE) + " bytes"));
    v.push_back(statFor(eventInfo, dir_, "eventinfo", "Variable-length", "variable"));
    v.push_back(statFor(payments, dir_, "payments", "Fixed-length", std::to_string(PAYMENT_RECORD_SIZE) + " bytes"));
    return v;
}

bool Database::verifyAll(std::vector<std::string> &report)
{
    report.clear();
    std::string err;
    if (!requireAdmin(err)) { report.push_back(err); return false; }
    refreshFromDisk();
    bool ok = true;
    std::vector<std::string> r;
    report.push_back("--- events ---");
    ok = events.verifyIndexes(r) && ok;
    report.insert(report.end(), r.begin(), r.end());
    report.push_back("--- participants ---");
    ok = participants.verifyIndexes(r) && ok;
    report.insert(report.end(), r.begin(), r.end());
    report.push_back("--- registrations ---");
    ok = registrations.verifyIndexes(r) && ok;
    report.insert(report.end(), r.begin(), r.end());
    report.push_back("--- eventinfo ---");
    ok = eventInfo.verifyIndexes(r) && ok;
    report.insert(report.end(), r.begin(), r.end());
    report.push_back("--- payments ---");
    ok = payments.verifyIndexes(r) && ok;
    report.insert(report.end(), r.begin(), r.end());
    return ok;
}

bool Database::compactAll(std::string &err)
{
    if (!requireAdmin(err)) return false;
    WriteGuard g(*this, err);
    if (!g.ok()) return false;
    if (!events.compact(err)) return false;
    if (!participants.compact(err)) return false;
    if (!registrations.compact(err)) return false;
    if (!eventInfo.compact(err)) return false;
    if (!payments.compact(err)) return false;
    rebuildEmailIndex();
    log("Files compacted: deleted records removed, indexes rebuilt");
    return true;
}

uint64_t Database::totalInserts() const { return events.ops.inserts + participants.ops.inserts + registrations.ops.inserts + eventInfo.ops.inserts + payments.ops.inserts; }
uint64_t Database::totalUpdates() const { return events.ops.updates + participants.ops.updates + registrations.ops.updates + eventInfo.ops.updates + payments.ops.updates; }
uint64_t Database::totalDeletes() const { return events.ops.deletes + participants.ops.deletes + registrations.ops.deletes + eventInfo.ops.deletes + payments.ops.deletes; }

void Database::setAutosave(bool on)
{
    events.setAutosave(on);
    participants.setAutosave(on);
    registrations.setAutosave(on);
    eventInfo.setAutosave(on);
    payments.setAutosave(on);
}

void Database::saveAllIndexes()
{
    events.saveIndexes();
    participants.saveIndexes();
    registrations.saveIndexes();
    eventInfo.saveIndexes();
    payments.saveIndexes();
}

// ------------------------------------------------------- statistics (admin)
std::vector<EventStat> Database::eventStats()
{
    std::vector<EventStat> out;
    if (!admin_) return out;
    refreshFromDisk();
    std::map<int32_t, EventStat> byId;
    std::vector<Event> evs = events.inKeyOrder();
    for (size_t i = 0; i < evs.size(); ++i) byId[evs[i].id].event = evs[i];
    std::vector<Registration> regs = registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i) {
        std::map<int32_t, EventStat>::iterator it = byId.find(regs[i].eventId);
        if (it == byId.end()) continue;
        if (regs[i].status == "Confirmed") { ++it->second.confirmed; it->second.revenuePaise += regs[i].amountPaise; }
        else if (regs[i].status == "Pending") ++it->second.pending;
        else ++it->second.cancelled;
    }
    for (size_t i = 0; i < evs.size(); ++i) {
        EventStat s = byId[evs[i].id];
        s.seatsLeft = std::max(0, s.event.capacity - s.confirmed - s.pending);
        out.push_back(s);
    }
    return out;
}

RevenueSummary Database::revenueSummary()
{
    RevenueSummary r;
    if (!admin_) return r;
    refreshFromDisk();
    std::vector<Registration> regs = registrations.scanAll();
    for (size_t i = 0; i < regs.size(); ++i) {
        if (regs[i].status == "Confirmed") { ++r.confirmed; r.revenuePaise += regs[i].amountPaise; }
        else if (regs[i].status == "Pending") ++r.pending;
        else ++r.cancelled;
    }
    std::vector<Payment> pays = payments.scanAll();
    for (size_t i = 0; i < pays.size(); ++i) {
        if (pays[i].status == "Success") ++r.paymentsSuccess;
        else if (pays[i].status == "Failed") ++r.paymentsFailed;
        else if (pays[i].status == "Cancelled") ++r.paymentsCancelled;
        else if (pays[i].status == "Refunded") { ++r.paymentsRefunded; r.refundedPaise += pays[i].amountPaise; }
    }
    return r;
}

Table Database::paymentsTable()
{
    Table t;
    t.cols = {{"Payment ID", true}, {"Registration ID", true}, {"Ticket ID", false}, {"Amount (Rs)", true},
              {"Method", false}, {"Status", false}, {"Reference", false}, {"Time", false}};
    if (!admin_) return t;
    refreshFromDisk();
    std::vector<Payment> pays = payments.inKeyOrder();
    for (size_t i = 0; i < pays.size(); ++i) {
        Registration r;
        std::string ticket = registrations.get(pays[i].registrationId, r) && !r.ticketId.empty() ? r.ticketId : "-";
        t.rows.push_back({std::to_string(pays[i].id), std::to_string(pays[i].registrationId), ticket,
                          formatRupees(pays[i].amountPaise), pays[i].method, pays[i].status, pays[i].reference,
                          formatTimestamp(pays[i].timestamp)});
    }
    return t;
}

bool Database::integrityReport(std::vector<std::string> &lines)
{
    lines.clear();
    std::string err;
    if (!requireAdmin(err)) { lines.push_back(err); return false; }
    refreshFromDisk();
    std::vector<Registration> regs = registrations.scanAll();
    std::vector<Payment> pays = payments.scanAll();
    size_t noEvent = 0, noPerson = 0, noTicket = 0, ticketOnUnpaid = 0, legacyNoPayment = 0;
    size_t orphanPayments = 0, successOnNonConfirmed = 0, duplicates = 0, overCapacity = 0;
    std::map<int32_t, bool> hasSuccess;
    std::map<int32_t, std::string> statusOf;
    for (size_t i = 0; i < regs.size(); ++i) statusOf[regs[i].id] = regs[i].status;
    for (size_t i = 0; i < pays.size(); ++i) {
        std::map<int32_t, std::string>::iterator it = statusOf.find(pays[i].registrationId);
        if (it == statusOf.end()) { ++orphanPayments; continue; }
        if (pays[i].status == "Success") {
            hasSuccess[pays[i].registrationId] = true;
            if (it->second == "Pending") ++successOnNonConfirmed;
        }
    }
    std::set<std::pair<int32_t, int32_t>> active;
    std::map<int32_t, int> seats;
    for (size_t i = 0; i < regs.size(); ++i) {
        const Registration &r = regs[i];
        if (!events.exists(r.eventId)) ++noEvent;
        if (!participants.exists(r.participantId)) ++noPerson;
        if (r.status == "Confirmed") {
            if (r.ticketId.empty()) ++noTicket;
            if (!hasSuccess[r.id]) ++legacyNoPayment;
        } else if (r.status == "Pending" && !r.ticketId.empty()) {
            ++ticketOnUnpaid;
        }
        if (r.status != "Cancelled") {
            if (!active.insert(std::make_pair(r.participantId, r.eventId)).second) ++duplicates;
            ++seats[r.eventId];
        }
    }
    for (std::map<int32_t, int>::iterator it = seats.begin(); it != seats.end(); ++it) {
        Event ev;
        if (events.get(it->first, ev) && it->second > ev.capacity) ++overCapacity;
    }
    lines.push_back("Registrations checked: " + std::to_string(regs.size()) + ", payments checked: " + std::to_string(pays.size()));
    lines.push_back("Registrations pointing to a missing event: " + std::to_string(noEvent));
    lines.push_back("Registrations pointing to a missing participant: " + std::to_string(noPerson));
    lines.push_back("Confirmed registrations without a ticket ID: " + std::to_string(noTicket));
    lines.push_back("Duplicate active registrations (same participant and event): " + std::to_string(duplicates));
    lines.push_back("Events with more active registrations than seats: " + std::to_string(overCapacity));
    lines.push_back("Successful payments for registrations that are still Pending: " + std::to_string(successOnNonConfirmed));
    lines.push_back("Payment records whose registration was deleted (kept as a log): " + std::to_string(orphanPayments));
    lines.push_back("Confirmed registrations without a payment record (older sample data, informational): " + std::to_string(legacyNoPayment));
    lines.push_back("Pending registrations that carry a ticket ID (older sample data, informational): " + std::to_string(ticketOnUnpaid));
    bool ok = noEvent == 0 && noPerson == 0 && noTicket == 0 && duplicates == 0 && overCapacity == 0 && successOnNonConfirmed == 0;
    lines.push_back(ok ? "RESULT: no consistency problem found." : "RESULT: PROBLEMS FOUND - see the counts above.");
    return ok;
}

// -------------------------------------------------------------- sample data
namespace {
struct Rng {                                   // small deterministic generator (same data on every run)
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    uint32_t next() { s = s * 1664525u + 1013904223u; return s >> 8; }
    int range(int n) { return static_cast<int>(next() % static_cast<uint32_t>(n)); }
};
} // namespace

void Database::generateSample(int nEvents, int nParticipants, int nRegistrations)
{
    std::string err;
    if (!requireAdmin(err)) return;
    {
        WriteGuard g(*this, err);
        if (!g.ok()) return;
        static const char *evNames[] = {"Tech Fest", "Hackathon", "Cultural Night", "Robotics Workshop", "Coding Contest",
                                        "Career Fair", "Sports Meet", "AI Seminar", "Startup Pitch", "Photography Walk"};
        static const char *evCats[] = {"Technical", "Technical", "Cultural", "Workshop", "Technical",
                                       "Career", "Sports", "Seminar", "Career", "Cultural"};
        static const char *venues[] = {"Main Auditorium", "Seminar Hall", "Open Air Theatre", "CS Lab Block", "Sports Ground", "Library Hall"};
        static const char *first[] = {"Asha", "Ravi", "Meena", "Kiran", "Divya", "Arjun", "Sneha", "Rohan", "Pooja", "Vikram",
                                      "Anita", "Suresh", "Lakshmi", "Manoj", "Nisha", "Harish"};
        static const char *last[] = {"Rao", "Kumar", "Patil", "Shetty", "Gowda", "Nayak", "Hegde", "Reddy", "Naik", "Bhat"};
        static const char *colleges[] = {"GM University", "Bapuji Institute", "PES College", "JSS Institute", "SJM College"};

        Rng rng(static_cast<uint32_t>(events.count() * 31 + participants.count() * 17 + 12345));
        setAutosave(false);
        for (int i = 0; i < nEvents; ++i) {
            Event e;
            size_t serial = events.count() + 1;
            e.name = std::string(evNames[serial % 10]) + " " + std::to_string(2026 + (serial / 10));
            char date[40];
            std::snprintf(date, sizeof(date), "2026-%02d-%02d", 11 + rng.range(2), 1 + rng.range(28));
            e.date = date;
            e.venue = venues[rng.range(6)];
            e.capacity = 200 + rng.range(19) * 100;
            e.pricePaise = rng.range(6) * 10000;           // Rs 0 .. Rs 500
            if (!events.add(e, err)) continue;
            EventInfo info;
            info.id = e.id;
            info.category = evCats[serial % 10];
            info.description = "Join us for " + e.name + " at " + e.venue + ". Open to all students; bring your college ID card.";
            eventInfo.add(info, err);
        }
        // older events (from the first version) have no details yet: give them some
        std::vector<Event> all = events.scanAll();
        for (size_t i = 0; i < all.size(); ++i) {
            if (eventInfo.exists(all[i].id)) continue;
            EventInfo info;
            info.id = all[i].id;
            info.category = eventCategories()[static_cast<size_t>(all[i].id) % 7];
            info.description = "Event details will be announced soon.";
            eventInfo.add(info, err);
        }
        for (int i = 0; i < nParticipants; ++i) {
            Participant p;
            size_t serial = participants.count() + 1;
            p.name = std::string(first[rng.range(16)]) + " " + last[rng.range(10)];
            p.email = toLower(p.name.substr(0, p.name.find(' '))) + std::to_string(serial) + "@example.com";
            char ph[16];
            std::snprintf(ph, sizeof(ph), "98%08d", rng.range(100000000));
            p.phone = ph;
            p.college = colleges[rng.range(5)];
            participants.add(p, err);
        }
        saveAllIndexes();
        setAutosave(true);
        rebuildEmailIndex();
    }
    size_t made = generateRegistrations(static_cast<size_t>(nRegistrations));
    log("Sample data generated: " + std::to_string(nEvents) + " events, " + std::to_string(nParticipants) +
        " participants, " + std::to_string(made) + " registrations");
}

size_t Database::generateRegistrations(size_t count)
{
    std::string err;
    if (!requireAdmin(err)) return 0;
    WriteGuard g(*this, err);
    if (!g.ok()) return 0;
    std::vector<Event> evs = events.scanAll();
    std::vector<Participant> pars = participants.scanAll();
    if (evs.empty() || pars.empty() || count == 0) return 0;

    // remember existing registrations in memory so duplicates / full events are detected fast
    std::set<std::pair<int32_t, int32_t>> taken;
    std::map<int32_t, int> seats;
    std::vector<Registration> existing = registrations.scanAll();
    for (size_t i = 0; i < existing.size(); ++i)
        if (existing[i].status != "Cancelled") {
            taken.insert(std::make_pair(existing[i].participantId, existing[i].eventId));
            ++seats[existing[i].eventId];
        }

    Rng rng(static_cast<uint32_t>(registrations.count() * 7 + 99));
    static const char *types[] = {"Standard", "Standard", "VIP", "Student"};
    setAutosave(false);
    size_t made = 0, attempts = 0;
    while (made < count && attempts < count * 30) {
        ++attempts;
        const Event &ev = evs[static_cast<size_t>(rng.range(static_cast<int>(evs.size())))];
        const Participant &p = pars[static_cast<size_t>(rng.range(static_cast<int>(pars.size())))];
        int roll = rng.range(10);
        std::string status = roll < 7 ? "Confirmed" : (roll < 9 ? "Pending" : "Cancelled");
        if (status != "Cancelled") {
            if (taken.count(std::make_pair(p.id, ev.id)) || seats[ev.id] >= ev.capacity) continue;
        }
        Registration r;
        if (!createRegistration(ev, p.id, types[rng.range(4)], status, "SAMPLE", r, err)) continue;
        if (status != "Cancelled") {
            taken.insert(std::make_pair(p.id, ev.id));
            ++seats[ev.id];
        }
        ++made;
    }
    saveAllIndexes();
    setAutosave(true);
    return made;
}

} // namespace evara
