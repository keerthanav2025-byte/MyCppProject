// Database.h - the "engine" shared by the Student Portal and the Admin Portal.
// Owns the data files, their stores and indexes, and enforces the business rules.
// This code does not use Qt, so it can be tested on its own.
//
// PERMISSIONS
//   A Database starts as a STUDENT-level object: every administrative operation refuses to run
//   ("Not authorized"). Only Database::elevate() with a valid AdminSession (from Auth::login)
//   switches the object to administrator level. The Student program never calls elevate().
//   Students use StudentService (StudentService.h), which offers only safe, ownership-checked operations.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Algorithms.h"
#include "Auth.h"
#include "FileLock.h"
#include "RecordStore.h"
#include "Records.h"

namespace evara {

enum class Entity { Events = 0, Participants = 1, Registrations = 2 };

std::string entityName(Entity e);                 // "Events", ...
std::string entityFileName(Entity e);             // "events.dat", ...
Table emptyTable(Entity e);                       // column definitions only
std::vector<std::string> toRow(const Event &r);
std::vector<std::string> toRow(const Participant &r);
std::vector<std::string> toRow(const Registration &r);

struct AccessResult {
    bool ok = false;
    std::string message;                          // error text when !ok
    Table table;                                  // records returned
    std::vector<std::string> details;             // explanation lines (method, offsets, I/O counts)
};

struct FileStat {
    std::string file, kind, recordSize;
    int64_t slotTotal = 0, active = 0, deleted = 0, bytes = 0, indexBytes = 0;
};

struct EventStat {
    Event event;
    int confirmed = 0, pending = 0, cancelled = 0;
    int seatsLeft = 0;
    int64_t revenuePaise = 0;                     // sum of the amounts of Confirmed registrations
};

struct RevenueSummary {
    int64_t revenuePaise = 0;                     // Confirmed registrations
    int64_t refundedPaise = 0;                    // simulated refunds recorded in payments.dat
    size_t confirmed = 0, pending = 0, cancelled = 0;
    size_t paymentsSuccess = 0, paymentsFailed = 0, paymentsCancelled = 0, paymentsRefunded = 0;
};

class StudentService;

class Database {
    // The data files must be declared BEFORE the stores that use them.
    std::string dir_;
    FixedRecordFile evFile_;
    VarRecordFile paFile_;
    FixedRecordFile rgFile_;
    VarRecordFile eiFile_;
    FixedRecordFile pyFile_;
    FileLock lock_;
    int lockDepth_ = 0;

public:
    explicit Database(const std::string &dataDir);

    bool open(std::string &err);                  // creates the folder/files when missing
    const std::string &dataDir() const { return dir_; }
    std::vector<std::string> openNotes;           // e.g. "events: indexes loaded from index files"

    // ---- the stores (public so the admin pages can show their indexes) ----
    EventStore events;                            // events.dat        fixed 128 bytes
    ParticipantStore participants;                // participants.dat  variable length
    RegistrationStore registrations;              // registrations.dat fixed 64 bytes
    EventInfoStore eventInfo;                     // eventinfo.dat     variable length (category, description)
    PaymentStore payments;                        // payments.dat      fixed 80 bytes

    // ---- access control ----
    void elevate(const std::shared_ptr<AdminSession> &session);   // needs a valid session
    void dropAdmin() { admin_ = false; }
    bool isAdmin() const { return admin_; }

    // ---- several programs may use the same files: re-read indexes if another one changed a file ----
    void refreshFromDisk();

    // ================= administrator operations (all refuse without elevation) =================
    bool addEvent(Event &e, const EventInfo &info, std::string &err);
    bool addEvent(Event &e, std::string &err);                                  // category "General"
    bool updateEvent(const Event &e, const EventInfo &info, std::string &err);
    bool updateEvent(const Event &e, std::string &err);                         // keeps the existing details
    bool deleteEvent(int32_t id, std::string &err);

    bool addParticipant(Participant &p, std::string &err);
    bool updateParticipant(const Participant &p, std::string &err);
    bool deleteParticipant(int32_t id, std::string &err);

    // Registration made by an administrator (for example a desk registration).
    // A Confirmed registration gets a ticket and an OFFLINE payment record at once.
    bool registerParticipant(int32_t participantId, int32_t eventId, const std::string &ticketType,
                             const std::string &status, Registration &out, std::string &err);
    // Allowed changes: Pending -> Confirmed (offline payment) and Pending/Confirmed -> Cancelled.
    bool setRegistrationStatus(int32_t id, const std::string &status, std::string &err);
    bool deleteRegistration(int32_t id, std::string &err);

    Table table(Entity e, bool inKeyOrder = false);   // file order (sequential) or id order (via index)
    AccessResult sequentialAccess(Entity e, size_t maxRows);
    AccessResult directByRrn(Entity e, int64_t rrn);              // fixed-length files only
    AccessResult directById(Entity e, int32_t id);                // through the primary index
    AccessResult indexedSequential(Entity e, int32_t startKey, size_t count);

    std::vector<FileStat> fileStats();
    bool verifyAll(std::vector<std::string> &report);
    bool compactAll(std::string &err);
    uint64_t totalInserts() const;
    uint64_t totalUpdates() const;
    uint64_t totalDeletes() const;

    std::vector<EventStat> eventStats();
    RevenueSummary revenueSummary();
    Table paymentsTable();
    bool integrityReport(std::vector<std::string> &lines);        // cross-file checks, true if no violation

    void generateSample(int nEvents, int nParticipants, int nRegistrations);
    size_t generateRegistrations(size_t count);                   // returns how many were created

    std::vector<std::string> recentActivity(size_t n) const;
    const std::vector<std::pair<std::string, std::string>> &results() const;
    void noteResult(const std::string &operation, const std::string &text);

    // ================= safe for everybody =================
    static int32_t priceFor(const Event &e, const std::string &ticketType);
    EventInfo infoFor(int32_t eventId);               // events without details: category "General"
    void log(const std::string &text);

    // Holds the cross-program lock while a change is written (and re-reads changed files first).
    class WriteGuard {
    public:
        WriteGuard(Database &d, std::string &err) : d_(d)
        {
            if (d_.lockDepth_ == 0) {
                if (!d_.lock_.tryAcquire(3000)) {
                    err = "The data files are busy (another EVARA window is saving). Please try again.";
                    return;
                }
                d_.refreshFromDisk();
            }
            ++d_.lockDepth_;
            ok_ = true;
        }
        ~WriteGuard()
        {
            if (ok_ && --d_.lockDepth_ == 0) d_.lock_.release();
        }
        bool ok() const { return ok_; }

    private:
        Database &d_;
        bool ok_ = false;
    };

private:
    friend class StudentService;

    bool admin_ = false;
    std::vector<std::string> activity_;
    std::vector<std::pair<std::string, std::string>> results_;
    std::map<std::string, int32_t> emailIndex_;       // lower-case email -> participant id (unique)

    bool requireAdmin(std::string &err);
    void rebuildEmailIndex();
    bool findParticipantByEmail(const std::string &email, int32_t &id) const;
    int seatsTaken(int32_t eventId);                  // Confirmed + Pending registrations of an event
    bool addPayment(int32_t registrationId, int32_t amountPaise, const std::string &method,
                    const std::string &status, const std::string &referencePrefix, Payment &out, std::string &err);
    bool createRegistration(const Event &ev, int32_t pid, const std::string &type, const std::string &status,
                            const std::string &payMethod, Registration &out, std::string &err);
    bool checkRegistrationAllowed(int32_t pid, const Event &ev, const std::string &status, std::string &err);
    void setAutosave(bool on);
    void saveAllIndexes();
};

} // namespace evara
