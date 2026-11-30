#include "FileLock.h"

#include <chrono>
#include <filesystem>
#include <thread>

namespace evara {

FileLock::FileLock(const std::string &dataDir) : path_(dataDir + "/.lock") {}

FileLock::~FileLock() { release(); }

bool FileLock::tryAcquire(int timeoutMs)
{
    if (held_) return true;
    namespace fs = std::filesystem;
    auto start = std::chrono::steady_clock::now();
    while (true) {
        std::error_code ec;
        if (fs::create_directory(path_, ec)) {            // true only for the program that created it
            held_ = true;
            return true;
        }
        auto t = fs::last_write_time(path_, ec);
        if (!ec) {
            auto age = fs::file_time_type::clock::now() - t;
            if (age > std::chrono::seconds(30)) {         // stale lock from a crashed program
                fs::remove(path_, ec);
                continue;
            }
        }
        if (std::chrono::steady_clock::now() - start > std::chrono::milliseconds(timeoutMs)) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
}

void FileLock::release()
{
    if (!held_) return;
    std::error_code ec;
    std::filesystem::remove(path_, ec);
    held_ = false;
}

} // namespace evara
