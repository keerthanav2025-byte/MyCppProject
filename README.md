# EVARA - Event Registration and Ticket Management System (version 2)

File Structures project (UE25IS3505), GM University, Davanagere.
C++17, Qt 6 Widgets, CMake, MinGW 64-bit. Storage: binary files written with `std::fstream`. No database.

## Three programs, one set of data files

| Program | Built from | Who uses it |
|---|---|---|
| `EVARA.exe` | `student/` | **Students.** Discover events, register, simulated payment, ticket, "My registrations". Contains no administrator pages. |
| `EVARA_Admin.exe` | `mainwindow.*`, `gui/`, `admin_main.cpp` | **Administrator.** Password required. All management pages and File Structures demonstrations. |
| `EVARA_AdminSetup.exe` | `tools/admin_setup.cpp` | **Administrator, once.** Creates or changes the administrator password. |

All three live in the same build folder and share the `data` folder next to them.
Both windows can be open at the same time: a registration made by a student appears in the Admin Portal and
an event created by the administrator appears in the Student Portal (the student event list refreshes by itself every 6 seconds).

## Folder layout (project root = D:\EVARA\EVARA)

| Path | Purpose |
|---|---|
| `CMakeLists.txt` | Builds the core library and the three programs |
| `core/` | Engine, **no Qt code**: files, indexes, trees, algorithms, `Database` (rules + permissions), `StudentService`, `Auth`, `Crypto`, `FileLock` |
| `gui/` | Admin pages and helpers shared by both windows (`UiHelpers`) |
| `student/` | Student Portal window, pages, registration wizard, ticket card |
| `tools/` | `admin_setup.cpp` |
| `tests/core_tests.cpp` | Automatic tests of the engine |
| `main.cpp` | Not used any more (kept only so that nothing is deleted) |
| `data/` (created at run time) | the binary files, index files, `activity.log`, `admin.auth`, `tmp/` |

## Data files (version 1 files are unchanged)

| File | Records | Layout |
|---|---|---|
| events.dat | fixed, 128 bytes | status(1) id(4) name(40) date(10) venue(40) capacity(4) price-in-paise(4) padding **(unchanged)** |
| participants.dat | variable | length(4) + status(1) id(4) then name, email, phone, college, each as length(2) + bytes **(unchanged)** |
| registrations.dat | fixed, 64 bytes | status(1) id(4) participantId(4) eventId(4) type(12) amount(4) status text(12) ticketId(20) padding **(unchanged)** |
| eventinfo.dat | variable | **new**: status(1) eventId(4) category, description (length + bytes). One record per event, id = event id |
| payments.dat | fixed, 80 bytes | **new**: status(1) id(4) registrationId(4) amount(4) method(12) status text(12) reference(20) time(8) padding |
| admin.auth | 60 bytes | **new**: "EVAU", version, iterations, 16-byte salt, 32-byte PBKDF2-SHA256 hash. No password. |
| admin.attempts | text | failed-login counter used for the lock-out |
| *.pidx, *.sidx | index files | primary (id -> offset) and secondary (key -> id) for every data file |

Why the old layouts did not need to change: category and description are new, variable-length data, so they went into
their own file instead of widening `events.dat`; payments are a new fixed-length file; a registration only needs its
existing status (Pending / Confirmed / Cancelled), ticket-id and amount fields. Existing records are therefore read exactly as before.

### Registration, payment and seat rules
* Pending = seat held, waiting for payment, **no ticket ID yet**. Confirmed = paid, ticket issued. Cancelled = seat released, ticket void.
* Seats taken = Confirmed + Pending. Checked while the data files are locked, so two programs cannot both take the last seat.
* Same participant (same email) cannot hold two active registrations for one event.
* A ticket and a Success payment record are created together; a failed or cancelled payment is only logged in payments.dat.
* Cancelling a paid registration adds a simulated "Refunded" entry; revenue = amounts of Confirmed registrations.
* Identifiers are auto-increment numbers kept in each file's header and never reused.

## Administrator setup (once)
1. Build the project.
2. Open Command Prompt in the build folder (the folder that contains `EVARA_Admin.exe`) and run `EVARA_AdminSetup.exe`.
3. Choose a password (at least 8 characters with a letter and a digit). The screen does not show what you type.
4. Start `EVARA_Admin.exe` and log in. To change the password later run `EVARA_AdminSetup.exe` again (it asks for the current one).
Give `EVARA_AdminSetup.exe` and `EVARA_Admin.exe` only to administrators. Students only need `EVARA.exe`.

## Security: what it does and what it does not
Does:
* The student program has no administrator screens and never asks for a password.
* Every privileged `Database` operation checks that the database object has been elevated; a student-level object refuses all of them
  ("Not authorized"), also if a page were opened by mistake. Tests prove this for every operation.
* Elevation needs a login session that only `Auth::login` can create. The password is stored as a salted PBKDF2-HMAC-SHA256 hash
  (120,000 iterations); wrong attempts cause a growing lock-out that survives a restart; the Admin Portal locks itself after 15 minutes without activity.
* Students can only view, pay for or cancel registrations that belong to the email + phone number they verified, and see only public event data.
* There is no administrator registration anywhere in the Student Portal.

Does not (important):
* It is a desktop program with local files. Someone who can change the program, replace the executable, edit or delete files in the `data`
  folder (for example delete `admin.attempts`, or read/modify the binary files directly) or use a debugger is **not** stopped.
* The data files are not encrypted. Phone numbers act as a weak second factor; a real system would email a one-time code.
* The permission check is inside the shared code, not enforced by the operating system.
Production would need: a server with its own database and access control, TLS, individual accounts with roles, audit logging,
encrypted storage and backups, a real payment gateway (never handling card data itself), and email/SMS verification.

## Build and run (Qt Creator)
1. Open `D:\EVARA\EVARA\CMakeLists.txt`, kit "Desktop Qt 6.12.0 MinGW 64-bit".
2. Build all (Ctrl+B). Choose which program to run with the green run-target selector (bottom left): `EVARA` (student), `EVARA_Admin`, `EVARA_AdminSetup`.
3. Or double-click the three .exe files in the build folder.

## Tests
Engine tests (no Qt): in Qt Creator add the CMake variable `EVARA_BUILD_TESTS` = ON, build, run `evara_core_tests.exe` in the build folder.
Expected last line: `... checks passed, 0 failed`.

## Known limits
* B-Tree and B+ Tree support insert, search and display; they live in memory and are rebuilt from the data file. No key deletion.
* Each change rewrites the small index files; fine for thousands of records, not millions.
* A Pending registration holds its seat until it is paid or cancelled (the registration record has no time stamp, to keep the old layout).
  The administrator can cancel stale Pending registrations.
* If a program crashes between two writes of one operation, the Admin "Check consistency" page reports the difference.
* Single computer only. The cross-program lock is a folder `data/.lock`; a lock older than 30 seconds is treated as stale.
* ## Application Screenshots
* ## Application Screenshots

### Student Portal

![Student Portal 1](screenshots/Screenshot%202026-10-25%20205923.png)

![Student Portal 2](screenshots/Screenshot%202026-10-25%20204253.png)

![Student Portal 3](screenshots/Screenshot%202026-10-25%20204310.png)

![Student Portal 4](screenshots/Screenshot%202026-10-25%20204328.png)

![Student Portal 5](screenshots/Screenshot%202026-10-25%20204153.png)

### Admin Portal

![Admin Portal 1](screenshots/Screenshot%202026-10-24%20233508.png)

![Admin Portal 2](screenshots/Screenshot%202026-10-25%20203634.png)

![Admin Portal 3](screenshots/Screenshot%202026-10-25%20203623.png)

![Admin Portal 4](screenshots/Screenshot%202026-10-24%20233520.png)
