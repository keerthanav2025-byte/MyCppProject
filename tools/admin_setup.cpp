// admin_setup.cpp - console tool that creates or changes the administrator password.
// Give this program only to the administrator. The password is stored as a salted PBKDF2 hash
// in data/admin.auth; the password itself is never saved.
#include <cstdlib>
#include <iostream>
#include <string>

#include "Auth.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#include <unistd.h>
#endif

static std::string readHidden(const std::string &prompt)
{
    std::cout << prompt << std::flush;
    std::string s;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    bool hidden = GetConsoleMode(h, &mode) != 0 && SetConsoleMode(h, mode & ~ENABLE_ECHO_INPUT) != 0;
    std::getline(std::cin, s);
    if (hidden) SetConsoleMode(h, mode);
#else
    termios oldt;
    bool hidden = tcgetattr(STDIN_FILENO, &oldt) == 0;
    if (hidden) {
        termios newt = oldt;
        newt.c_lflag &= ~static_cast<tcflag_t>(ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);
    }
    std::getline(std::cin, s);
    if (hidden) tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
#endif
    std::cout << "\n";
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) s.pop_back();
    return s;
}

int main(int argc, char *argv[])
{
    // The data folder is the "data" folder next to this program, or the folder given as the first argument.
    std::string exe = argc > 0 ? argv[0] : "";
    std::string dir = argc > 1 ? argv[1] : "";
    if (dir.empty()) {
        size_t slash = exe.find_last_of("/\\");
        dir = (slash == std::string::npos ? std::string(".") : exe.substr(0, slash)) + "/data";
    }
    std::cout << "EVARA administrator setup\nData folder: " << dir << "\n\n";
    std::string mk;
#ifdef _WIN32
    mk = "if not exist \"" + dir + "\" mkdir \"" + dir + "\"";
    for (size_t i = 0; i < mk.size(); ++i) if (mk[i] == '/') mk[i] = '\\';
#else
    mk = "mkdir -p \"" + dir + "\"";
#endif
    if (std::system(mk.c_str()) != 0) { std::cout << "Could not create the data folder.\n"; return 1; }

    evara::Auth auth(dir);
    std::string oldPw;
    if (auth.isConfigured()) {
        std::cout << "An administrator password already exists. To change it, enter the current password.\n";
        oldPw = readHidden("Current password: ");
    } else {
        std::cout << "No administrator password exists yet. Choose one now.\n";
    }
    std::cout << "Rules: at least 8 characters, with at least one letter and one digit.\n";
    std::string p1 = readHidden("New password: ");
    std::string p2 = readHidden("Repeat new password: ");
    if (p1 != p2) { std::cout << "The two passwords are different. Nothing was changed.\n"; return 1; }
    std::string err;
    if (!auth.setPassword(oldPw, p1, err)) { std::cout << "Not changed: " << err << "\n"; return 1; }
    std::cout << "Done. The administrator password has been saved (as a salted hash).\n";
    return 0;
}
