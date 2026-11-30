// Records.h - record structures, binary layouts and validation for EVARA.
//
// Three record types:
//   Event         -> FIXED-length record  (128 bytes)    file: events.dat
//   Registration  -> FIXED-length record  (64 bytes)     file: registrations.dat
//   Participant   -> VARIABLE-length record (length prefixed)  file: participants.dat
//
// Records are NEVER written to disk as raw C++ structs. Every field is written
// one by one in a documented layout (little-endian integers, zero padded text),
// so the file does not depend on compiler padding or std::string internals.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace evara {

typedef std::vector<uint8_t> Bytes;

struct Event {
    int32_t id = 0;
    std::string name;
    std::string date;          // "YYYY-MM-DD"
    std::string venue;
    int32_t capacity = 0;
    int32_t pricePaise = 0;    // price in paise (1 rupee = 100 paise) -> no floating point in the file
};

struct Participant {
    int32_t id = 0;
    std::string name;
    std::string email;
    std::string phone;
    std::string college;
};

struct Registration {
    int32_t id = 0;
    int32_t participantId = 0;
    int32_t eventId = 0;
    std::string ticketType;    // Standard / VIP / Student
    int32_t amountPaise = 0;
    std::string status;        // Confirmed / Pending / Cancelled
    std::string ticketId;      // e.g. TKT-0003-000012
};

// Extra event information (category and description). Kept in its OWN file (eventinfo.dat,
// variable length) so that the existing 128-byte events.dat layout does not change.
struct EventInfo {
    int32_t id = 0;            // same number as the event id
    std::string category;      // one of eventCategories()
    std::string description;
};

// One payment attempt or money movement for a registration (payments.dat, fixed length).
// Payments are SIMULATED. No card numbers or bank details are ever stored.
struct Payment {
    int32_t id = 0;
    int32_t registrationId = 0;
    int32_t amountPaise = 0;
    std::string method;        // UPI-SIM, CARD-SIM, NETBANK-SIM, OFFLINE, SAMPLE
    std::string status;        // Success, Failed, Cancelled, Refunded
    std::string reference;     // e.g. SIM-00000012
    int64_t timestamp = 0;     // seconds since 1970 (UTC)
};

// ----- fixed record sizes -----
constexpr uint32_t EVENT_RECORD_SIZE = 128;
constexpr uint32_t REGISTRATION_RECORD_SIZE = 64;
constexpr uint32_t PAYMENT_RECORD_SIZE = 80;

// ----- helpers -----
std::string toLower(const std::string &s);
bool isValidDate(const std::string &s);                 // strict YYYY-MM-DD with real calendar check
std::string formatRupees(int32_t paise);                // 125050 -> "1250.50"
int32_t rupeesToPaise(double rupees);
std::string makeTicketId(int32_t eventId, int32_t registrationId);
const std::vector<std::string> &ticketTypes();
const std::vector<std::string> &registrationStatuses();
const std::vector<std::string> &eventCategories();      // includes "General" for events without details
const std::vector<std::string> &paymentMethods();
const std::vector<std::string> &paymentStatuses();
std::string todayIso();                                 // local date "YYYY-MM-DD"
int64_t nowSeconds();
std::string formatTimestamp(int64_t seconds);           // local "YYYY-MM-DD HH:MM:SS"

// ----- traits: one per record type, used by the generic RecordStore -----
//   Layout of byte 0 in every record: status flag. 1 = active, 0 = deleted.
struct EventTraits {
    typedef Event Rec;
    static Bytes toBytes(const Event &r);                    // exactly EVENT_RECORD_SIZE bytes
    static bool fromBytes(const Bytes &b, Event &r);
    static std::string validate(const Event &r);             // "" when valid
    static int32_t getId(const Event &r) { return r.id; }
    static void setId(Event &r, int32_t id) { r.id = id; }
    static std::string secondaryKey(const Event &r);         // lower-case event name
};

struct ParticipantTraits {
    typedef Participant Rec;
    static Bytes toBytes(const Participant &r);              // variable length
    static bool fromBytes(const Bytes &b, Participant &r);
    static std::string validate(const Participant &r);
    static int32_t getId(const Participant &r) { return r.id; }
    static void setId(Participant &r, int32_t id) { r.id = id; }
    static std::string secondaryKey(const Participant &r);   // lower-case participant name
};

struct RegistrationTraits {
    typedef Registration Rec;
    static Bytes toBytes(const Registration &r);             // exactly REGISTRATION_RECORD_SIZE bytes
    static bool fromBytes(const Bytes &b, Registration &r);
    static std::string validate(const Registration &r);
    static int32_t getId(const Registration &r) { return r.id; }
    static void setId(Registration &r, int32_t id) { r.id = id; }
    static std::string secondaryKey(const Registration &r);  // event id, zero padded
};

struct EventInfoTraits {
    typedef EventInfo Rec;
    static Bytes toBytes(const EventInfo &r);                // variable length
    static bool fromBytes(const Bytes &b, EventInfo &r);
    static std::string validate(const EventInfo &r);
    static int32_t getId(const EventInfo &r) { return r.id; }
    static void setId(EventInfo &r, int32_t id) { r.id = id; }
    static std::string secondaryKey(const EventInfo &r);     // lower-case category
};

struct PaymentTraits {
    typedef Payment Rec;
    static Bytes toBytes(const Payment &r);                  // exactly PAYMENT_RECORD_SIZE bytes
    static bool fromBytes(const Bytes &b, Payment &r);
    static std::string validate(const Payment &r);
    static int32_t getId(const Payment &r) { return r.id; }
    static void setId(Payment &r, int32_t id) { r.id = id; }
    static std::string secondaryKey(const Payment &r);       // registration id, zero padded
};

} // namespace evara
