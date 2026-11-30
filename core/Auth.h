// Auth.h - administrator authentication for the LOCAL desktop application.
//
// How it works
//  * The administrator password is never stored. Only a random salt and a PBKDF2-HMAC-SHA256
//    hash (120,000 iterations) are saved in data/admin.auth.
//  * The password is chosen with the separate tool EVARA_AdminSetup, not inside the student
//    program. There is no way to create an administrator from the Student Portal.
//  * Login returns an AdminSession object. Database::elevate() needs a valid session, and every
//    privileged Database operation checks that the database has been elevated.
//  * Failed logins are counted in data/admin.attempts and cause a growing lock-out time.
//
// Limits (be honest in the viva): this protects normal use of the programs. It cannot protect
// against someone who can edit the source code, replace the executable, delete or edit the files
// in the data folder, or use a debugger. A production system needs a server, TLS, per-user
// accounts, audit logs and a real database with its own access control.
#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "Crypto.h"

namespace evara {

class AdminSession {
public:
    bool valid() const { return valid_; }

private:
    friend class Auth;
    AdminSession() = default;
    bool valid_ = false;
    uint64_t token_ = 0;
};

class Auth {
public:
    explicit Auth(const std::string &dataDir);

    bool isConfigured() const;
    // Creates or changes the password. When a password already exists the old one must be given.
    bool setPassword(const std::string &oldPassword, const std::string &newPassword, std::string &err);
    // Returns a valid session, or nullptr with an explanation in 'message'.
    std::shared_ptr<AdminSession> login(const std::string &password, std::string &message);
    int64_t lockedSecondsLeft() const;
    static std::string passwordPolicyError(const std::string &password);   // "" when acceptable

    // For tests: shorter delay after a failed attempt.
    void setFailureDelayMs(int ms) { failureDelayMs_ = ms; }

private:
    struct Record {
        uint32_t iterations = 0;
        crypto::ByteVec salt, hash;
    };
    bool readRecord(Record &r) const;
    bool verify(const Record &r, const std::string &password) const;
    int readFailures(int64_t &lastTime) const;
    void writeFailures(int count, int64_t lastTime) const;

    std::string authPath_, attemptsPath_;
    int failureDelayMs_ = 500;
};

} // namespace evara
