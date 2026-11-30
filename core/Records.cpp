#include "Records.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace evara {

// ---------------------------------------------------------------- helpers
std::string toLower(const std::string &s)
{
    std::string r = s;
    for (size_t i = 0; i < r.size(); ++i)
        r[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(r[i])));
    return r;
}

bool isValidDate(const std::string &s)
{
    if (s.size() != 10 || s[4] != '-' || s[7] != '-')
        return false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i == 4 || i == 7) continue;
        if (!std::isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    int y = std::atoi(s.substr(0, 4).c_str());
    int m = std::atoi(s.substr(5, 2).c_str());
    int d = std::atoi(s.substr(8, 2).c_str());
    if (y < 2000 || y > 2100 || m < 1 || m > 12 || d < 1) return false;
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = days[m - 1];
    bool leap = (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
    if (m == 2 && leap) maxDay = 29;
    return d <= maxDay;
}

std::string formatRupees(int32_t paise)
{
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d.%02d", paise / 100, paise % 100);
    return buf;
}

int32_t rupeesToPaise(double rupees)
{
    return static_cast<int32_t>(std::llround(rupees * 100.0));
}

std::string makeTicketId(int32_t eventId, int32_t registrationId)
{
    char buf[40];
    std::snprintf(buf, sizeof(buf), "TKT-%04d-%06d", eventId, registrationId);
    return buf;
}

const std::vector<std::string> &ticketTypes()
{
    static const std::vector<std::string> v = {"Standard", "VIP", "Student"};
    return v;
}

const std::vector<std::string> &registrationStatuses()
{
    static const std::vector<std::string> v = {"Confirmed", "Pending", "Cancelled"};
    return v;
}

const std::vector<std::string> &eventCategories()
{
    static const std::vector<std::string> v = {"Technical", "Cultural", "Sports", "Workshop", "Seminar", "Career", "Other", "General"};
    return v;
}

const std::vector<std::string> &paymentMethods()
{
    static const std::vector<std::string> v = {"UPI-SIM", "CARD-SIM", "NETBANK-SIM", "OFFLINE", "SAMPLE"};
    return v;
}

const std::vector<std::string> &paymentStatuses()
{
    static const std::vector<std::string> v = {"Success", "Failed", "Cancelled", "Refunded"};
    return v;
}

int64_t nowSeconds() { return static_cast<int64_t>(std::time(nullptr)); }

std::string todayIso()
{
    std::time_t now = std::time(nullptr);
    std::tm *lt = std::localtime(&now);
    char buf[16];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d", lt);
    return buf;
}

std::string formatTimestamp(int64_t seconds)
{
    if (seconds <= 0) return "-";
    std::time_t t = static_cast<std::time_t>(seconds);
    std::tm *lt = std::localtime(&t);
    char buf[24];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", lt);
    return buf;
}

static bool contains(const std::vector<std::string> &v, const std::string &s)
{
    return std::find(v.begin(), v.end(), s) != v.end();
}

// ------------------------------------------------- low level byte helpers
static void putU32(Bytes &b, uint32_t v)
{
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}

static uint32_t getU32(const Bytes &b, size_t pos)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(b[pos + i]) << (8 * i);
    return v;
}

static void putU64(Bytes &b, uint64_t v)
{
    for (int i = 0; i < 8; ++i) b.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xFF));
}

static uint64_t getU64(const Bytes &b, size_t pos)
{
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(b[pos + i]) << (8 * i);
    return v;
}

static void putFixed(Bytes &b, const std::string &s, size_t width)
{
    for (size_t i = 0; i < width; ++i)
        b.push_back(i < s.size() ? static_cast<uint8_t>(s[i]) : 0);
}

static std::string getFixed(const Bytes &b, size_t pos, size_t width)
{
    std::string s;
    for (size_t i = 0; i < width && b[pos + i] != 0; ++i) s.push_back(static_cast<char>(b[pos + i]));
    return s;
}

static void putVarString(Bytes &b, const std::string &s)       // u16 length + bytes
{
    b.push_back(static_cast<uint8_t>(s.size() & 0xFF));
    b.push_back(static_cast<uint8_t>((s.size() >> 8) & 0xFF));
    for (size_t i = 0; i < s.size(); ++i) b.push_back(static_cast<uint8_t>(s[i]));
}

static bool getVarString(const Bytes &b, size_t &pos, std::string &out)
{
    if (pos + 2 > b.size()) return false;
    size_t len = b[pos] | (static_cast<size_t>(b[pos + 1]) << 8);
    pos += 2;
    if (pos + len > b.size()) return false;
    out.assign(reinterpret_cast<const char *>(&b[pos]), len);
    pos += len;
    return true;
}

// ================================================================= Event
// Layout (128 bytes):
//   0        status (1 = active, 0 = deleted)
//   1..4     id            (int32, little endian)
//   5..44    name          (40 bytes, zero padded)
//   45..54   date          (10 bytes "YYYY-MM-DD")
//   55..94   venue         (40 bytes, zero padded)
//   95..98   capacity      (int32)
//   99..102  price in paise(int32)
//   103..127 padding (zeros)
Bytes EventTraits::toBytes(const Event &r)
{
    Bytes b;
    b.reserve(EVENT_RECORD_SIZE);
    b.push_back(1);
    putU32(b, static_cast<uint32_t>(r.id));
    putFixed(b, r.name, 40);
    putFixed(b, r.date, 10);
    putFixed(b, r.venue, 40);
    putU32(b, static_cast<uint32_t>(r.capacity));
    putU32(b, static_cast<uint32_t>(r.pricePaise));
    b.resize(EVENT_RECORD_SIZE, 0);
    return b;
}

bool EventTraits::fromBytes(const Bytes &b, Event &r)
{
    if (b.size() != EVENT_RECORD_SIZE) return false;
    r.id = static_cast<int32_t>(getU32(b, 1));
    r.name = getFixed(b, 5, 40);
    r.date = getFixed(b, 45, 10);
    r.venue = getFixed(b, 55, 40);
    r.capacity = static_cast<int32_t>(getU32(b, 95));
    r.pricePaise = static_cast<int32_t>(getU32(b, 99));
    return true;
}

std::string EventTraits::validate(const Event &r)
{
    if (r.name.empty()) return "Event name is required.";
    if (r.name.size() > 40) return "Event name must be at most 40 characters.";
    if (!isValidDate(r.date)) return "Date must be a real date in the format YYYY-MM-DD.";
    if (r.venue.empty()) return "Venue is required.";
    if (r.venue.size() > 40) return "Venue must be at most 40 characters.";
    if (r.capacity < 1 || r.capacity > 100000) return "Capacity must be between 1 and 100000.";
    if (r.pricePaise < 0) return "Ticket price cannot be negative.";
    return "";
}

std::string EventTraits::secondaryKey(const Event &r) { return toLower(r.name); }

// ============================================================ Registration
// Layout (64 bytes):
//   0 status | 1..4 id | 5..8 participantId | 9..12 eventId
//   13..24 ticketType (12) | 25..28 amount paise | 29..40 status text (12)
//   41..60 ticketId (20) | 61..63 padding
Bytes RegistrationTraits::toBytes(const Registration &r)
{
    Bytes b;
    b.reserve(REGISTRATION_RECORD_SIZE);
    b.push_back(1);
    putU32(b, static_cast<uint32_t>(r.id));
    putU32(b, static_cast<uint32_t>(r.participantId));
    putU32(b, static_cast<uint32_t>(r.eventId));
    putFixed(b, r.ticketType, 12);
    putU32(b, static_cast<uint32_t>(r.amountPaise));
    putFixed(b, r.status, 12);
    putFixed(b, r.ticketId, 20);
    b.resize(REGISTRATION_RECORD_SIZE, 0);
    return b;
}

bool RegistrationTraits::fromBytes(const Bytes &b, Registration &r)
{
    if (b.size() != REGISTRATION_RECORD_SIZE) return false;
    r.id = static_cast<int32_t>(getU32(b, 1));
    r.participantId = static_cast<int32_t>(getU32(b, 5));
    r.eventId = static_cast<int32_t>(getU32(b, 9));
    r.ticketType = getFixed(b, 13, 12);
    r.amountPaise = static_cast<int32_t>(getU32(b, 25));
    r.status = getFixed(b, 29, 12);
    r.ticketId = getFixed(b, 41, 20);
    return true;
}

std::string RegistrationTraits::validate(const Registration &r)
{
    if (r.participantId < 1) return "Participant ID must be a positive number.";
    if (r.eventId < 1) return "Event ID must be a positive number.";
    if (!contains(ticketTypes(), r.ticketType)) return "Ticket type must be Standard, VIP or Student.";
    if (!contains(registrationStatuses(), r.status)) return "Status must be Confirmed, Pending or Cancelled.";
    if (r.amountPaise < 0) return "Amount cannot be negative.";
    if (r.ticketId.size() > 20) return "Ticket ID too long.";
    return "";
}

std::string RegistrationTraits::secondaryKey(const Registration &r)
{
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08d", r.eventId);
    return buf;
}

// ============================================================ Participant
// Variable length. On disk the file adds a 4-byte length in front (see
// VarRecordFile); the payload produced here is:
//   status(1) | id(4) | name | email | phone | college
// where every string is   u16 length + bytes.
Bytes ParticipantTraits::toBytes(const Participant &r)
{
    Bytes b;
    b.push_back(1);
    putU32(b, static_cast<uint32_t>(r.id));
    putVarString(b, r.name);
    putVarString(b, r.email);
    putVarString(b, r.phone);
    putVarString(b, r.college);
    return b;
}

bool ParticipantTraits::fromBytes(const Bytes &b, Participant &r)
{
    if (b.size() < 5 + 8) return false;
    r.id = static_cast<int32_t>(getU32(b, 1));
    size_t pos = 5;
    return getVarString(b, pos, r.name) && getVarString(b, pos, r.email) &&
           getVarString(b, pos, r.phone) && getVarString(b, pos, r.college);
}

std::string ParticipantTraits::validate(const Participant &r)
{
    if (r.name.empty()) return "Participant name is required.";
    if (r.name.size() > 60) return "Name must be at most 60 characters.";
    size_t at = r.email.find('@');
    if (r.email.empty() || r.email.size() > 80) return "Email is required (max 80 characters).";
    if (at == std::string::npos || at == 0 || r.email.find('@', at + 1) != std::string::npos)
        return "Email must contain exactly one '@' with text before it.";
    size_t dot = r.email.find('.', at);
    if (dot == std::string::npos || dot == at + 1 || dot + 1 >= r.email.size())
        return "Email must have a domain such as name@example.com.";
    if (r.phone.size() < 10 || r.phone.size() > 15) return "Phone must have 10 to 15 digits.";
    for (size_t i = 0; i < r.phone.size(); ++i)
        if (!std::isdigit(static_cast<unsigned char>(r.phone[i]))) return "Phone must contain digits only.";
    if (r.college.size() > 60) return "College must be at most 60 characters.";
    return "";
}

std::string ParticipantTraits::secondaryKey(const Participant &r) { return toLower(r.name); }

// =========================================================== EventInfo
// Variable length payload: status(1) | event id(4) | category (u16 len + bytes) | description (u16 len + bytes)
Bytes EventInfoTraits::toBytes(const EventInfo &r)
{
    Bytes b;
    b.push_back(1);
    putU32(b, static_cast<uint32_t>(r.id));
    putVarString(b, r.category);
    putVarString(b, r.description);
    return b;
}

bool EventInfoTraits::fromBytes(const Bytes &b, EventInfo &r)
{
    if (b.size() < 5 + 4) return false;
    r.id = static_cast<int32_t>(getU32(b, 1));
    size_t pos = 5;
    return getVarString(b, pos, r.category) && getVarString(b, pos, r.description);
}

std::string EventInfoTraits::validate(const EventInfo &r)
{
    if (r.id < 1) return "Event details need a valid event id.";
    if (!contains(eventCategories(), r.category)) return "Category must be one of the listed categories.";
    if (r.description.size() > 500) return "Description must be at most 500 characters.";
    return "";
}

std::string EventInfoTraits::secondaryKey(const EventInfo &r) { return toLower(r.category); }

// ============================================================== Payment
// Layout (80 bytes):
//   0 status flag | 1..4 id | 5..8 registrationId | 9..12 amount paise
//   13..24 method (12) | 25..36 payment status text (12) | 37..56 reference (20)
//   57..64 timestamp (int64) | 65..79 padding
Bytes PaymentTraits::toBytes(const Payment &r)
{
    Bytes b;
    b.reserve(PAYMENT_RECORD_SIZE);
    b.push_back(1);
    putU32(b, static_cast<uint32_t>(r.id));
    putU32(b, static_cast<uint32_t>(r.registrationId));
    putU32(b, static_cast<uint32_t>(r.amountPaise));
    putFixed(b, r.method, 12);
    putFixed(b, r.status, 12);
    putFixed(b, r.reference, 20);
    putU64(b, static_cast<uint64_t>(r.timestamp));
    b.resize(PAYMENT_RECORD_SIZE, 0);
    return b;
}

bool PaymentTraits::fromBytes(const Bytes &b, Payment &r)
{
    if (b.size() != PAYMENT_RECORD_SIZE) return false;
    r.id = static_cast<int32_t>(getU32(b, 1));
    r.registrationId = static_cast<int32_t>(getU32(b, 5));
    r.amountPaise = static_cast<int32_t>(getU32(b, 9));
    r.method = getFixed(b, 13, 12);
    r.status = getFixed(b, 25, 12);
    r.reference = getFixed(b, 37, 20);
    r.timestamp = static_cast<int64_t>(getU64(b, 57));
    return true;
}

std::string PaymentTraits::validate(const Payment &r)
{
    if (r.registrationId < 1) return "Payment needs a registration id.";
    if (r.amountPaise < 0) return "Payment amount cannot be negative.";
    if (!contains(paymentMethods(), r.method)) return "Unknown payment method.";
    if (!contains(paymentStatuses(), r.status)) return "Unknown payment status.";
    if (r.reference.size() > 20) return "Payment reference too long.";
    return "";
}

std::string PaymentTraits::secondaryKey(const Payment &r)
{
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%08d", r.registrationId);
    return buf;
}

} // namespace evara
