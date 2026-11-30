#include "Auth.h"

#include <chrono>
#include <cctype>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <thread>

namespace evara {

static const uint32_t ITERATIONS = 120000;

Auth::Auth(const std::string &dataDir)
    : authPath_(dataDir + "/admin.auth"), attemptsPath_(dataDir + "/admin.attempts")
{
}

// File format of admin.auth (60 bytes): "EVAU" | version u32 = 1 | iterations u32 | salt 16 | hash 32
bool Auth::readRecord(Record &r) const
{
    std::ifstream in(authPath_, std::ios::binary);
    if (!in) return false;
    unsigned char buf[60];
    if (!in.read(reinterpret_cast<char *>(buf), 60)) return false;
    if (std::memcmp(buf, "EVAU", 4) != 0) return false;
    auto rd = [&](int pos) {
        return static_cast<uint32_t>(buf[pos]) | (static_cast<uint32_t>(buf[pos + 1]) << 8) |
               (static_cast<uint32_t>(buf[pos + 2]) << 16) | (static_cast<uint32_t>(buf[pos + 3]) << 24);
    };
    if (rd(4) != 1) return false;
    r.iterations = rd(8);
    if (r.iterations < 1000 || r.iterations > 10000000) return false;
    r.salt.assign(buf + 12, buf + 28);
    r.hash.assign(buf + 28, buf + 60);
    return true;
}

bool Auth::isConfigured() const
{
    Record r;
    return readRecord(r);
}

bool Auth::verify(const Record &r, const std::string &password) const
{
    crypto::ByteVec h = crypto::pbkdf2Sha256(password, r.salt, r.iterations, 32);
    return crypto::constantTimeEqual(h, r.hash);
}

std::string Auth::passwordPolicyError(const std::string &p)
{
    if (p.size() < 8) return "The password must have at least 8 characters.";
    bool letter = false, digit = false;
    for (size_t i = 0; i < p.size(); ++i) {
        if (std::isalpha(static_cast<unsigned char>(p[i]))) letter = true;
        if (std::isdigit(static_cast<unsigned char>(p[i]))) digit = true;
    }
    if (!letter || !digit) return "The password must contain at least one letter and one digit.";
    return "";
}

bool Auth::setPassword(const std::string &oldPassword, const std::string &newPassword, std::string &err)
{
    Record existing;
    if (readRecord(existing) && !verify(existing, oldPassword)) {
        err = "The current password is wrong.";
        return false;
    }
    err = passwordPolicyError(newPassword);
    if (!err.empty()) return false;

    Record r;
    r.iterations = ITERATIONS;
    r.salt = crypto::randomBytes(16);
    r.hash = crypto::pbkdf2Sha256(newPassword, r.salt, r.iterations, 32);
    std::ofstream o(authPath_, std::ios::binary | std::ios::trunc);
    if (!o) {
        err = "Cannot write " + authPath_;
        return false;
    }
    unsigned char head[12];
    std::memcpy(head, "EVAU", 4);
    uint32_t version = 1;
    for (int i = 0; i < 4; ++i) head[4 + i] = static_cast<unsigned char>((version >> (8 * i)) & 0xFF);
    for (int i = 0; i < 4; ++i) head[8 + i] = static_cast<unsigned char>((r.iterations >> (8 * i)) & 0xFF);
    o.write(reinterpret_cast<char *>(head), 12);
    o.write(reinterpret_cast<const char *>(r.salt.data()), 16);
    o.write(reinterpret_cast<const char *>(r.hash.data()), 32);
    o.flush();
    if (!o) {
        err = "Writing the password file failed.";
        return false;
    }
    std::error_code ec;
    std::filesystem::remove(attemptsPath_, ec);
    return true;
}

// admin.attempts is a one-line text file: "<failures> <time of last failure>"
int Auth::readFailures(int64_t &lastTime) const
{
    std::ifstream in(attemptsPath_);
    long long c = 0, t = 0;
    if (!(in >> c >> t) || c < 0) {
        lastTime = 0;
        return 0;
    }
    lastTime = t;
    return static_cast<int>(c);
}

void Auth::writeFailures(int count, int64_t lastTime) const
{
    std::ofstream o(attemptsPath_, std::ios::trunc);
    if (o) o << count << " " << lastTime << "\n";
}

int64_t Auth::lockedSecondsLeft() const
{
    int64_t last = 0;
    int fails = readFailures(last);
    if (fails < 5) return 0;
    int64_t duration = 30;                         // 5th failure: 30 s, then 60 s, 120 s ... up to 15 minutes
    for (int i = 5; i < fails && duration < 900; ++i) duration *= 2;
    if (duration > 900) duration = 900;
    int64_t left = last + duration - static_cast<int64_t>(std::time(nullptr));
    return left > 0 ? left : 0;
}

std::shared_ptr<AdminSession> Auth::login(const std::string &password, std::string &message)
{
    Record r;
    if (!readRecord(r)) {
        message = "The administrator account has not been set up on this computer.";
        return nullptr;
    }
    int64_t left = lockedSecondsLeft();
    if (left > 0) {
        message = "Too many failed attempts. Try again in " + std::to_string(left) + " seconds.";
        return nullptr;
    }
    if (!verify(r, password)) {
        int64_t last = 0;
        int fails = readFailures(last) + 1;
        writeFailures(fails, static_cast<int64_t>(std::time(nullptr)));
        if (failureDelayMs_ > 0) std::this_thread::sleep_for(std::chrono::milliseconds(failureDelayMs_));
        message = fails >= 5 ? "Wrong password. Too many failed attempts: login is locked for a while."
                             : "Wrong password.";
        return nullptr;
    }
    std::error_code ec;
    std::filesystem::remove(attemptsPath_, ec);
    std::shared_ptr<AdminSession> s(new AdminSession());
    s->valid_ = true;
    crypto::ByteVec t = crypto::randomBytes(8);
    for (size_t i = 0; i < 8; ++i) s->token_ = (s->token_ << 8) | t[i];
    return s;
}

} // namespace evara
