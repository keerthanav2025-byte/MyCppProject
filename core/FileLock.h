// FileLock.h - a tiny cross-program lock for the data folder.
// Two EVARA programs (Student and Admin) may be open at the same time. Before changing any data
// file a program takes this lock by creating the folder "data/.lock" (creating a folder is an
// all-or-nothing operation, so only one program can succeed) and removes it afterwards.
// A lock older than 30 seconds is treated as left over from a crash and removed.
#pragma once

#include <string>

namespace evara {

class FileLock {
public:
    explicit FileLock(const std::string &dataDir);
    ~FileLock();
    bool tryAcquire(int timeoutMs = 3000);
    void release();
    bool held() const { return held_; }

private:
    std::string path_;
    bool held_ = false;
};

} // namespace evara
