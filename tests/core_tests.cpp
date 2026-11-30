// core_tests.cpp - automated tests for the EVARA core engine (no Qt needed).
// Build:  g++ -std=c++17 -I../core core_tests.cpp ../core/*.cpp -o core_tests
// Run  :  core_tests
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <random>

#include "Auth.h"
#include "Database.h"
#include "StudentService.h"
#include "Trees.h"

using namespace evara;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (cond) { ++g_pass; }                                                       \
        else { ++g_fail; std::cout << "  FAIL (line " << __LINE__ << "): " #cond "\n"; } \
    } while (0)

// Opens a database and elevates it to administrator level (creating a test password if needed).
static bool openAdmin(Database &db, const std::string &dir, std::string &err)
{
    if (!db.open(err)) return false;
    Auth auth(dir);
    auth.setFailureDelayMs(0);
    if (!auth.isConfigured() && !auth.setPassword("", "Test1234pass", err)) return false;
    std::shared_ptr<AdminSession> s = auth.login("Test1234pass", err);
    if (!s) return false;
    db.elevate(s);
    return db.isAdmin();
}

static void section(const char *name) { std::cout << "[TEST] " << name << "\n"; }

static Event mkEvent(const std::string &n, const std::string &d = "2026-12-05", int cap = 100, int price = 25000)
{
    Event e; e.name = n; e.date = d; e.venue = "Hall A"; e.capacity = cap; e.pricePaise = price; return e;
}
static Participant mkPart(const std::string &n, const std::string &mail = "a@b.com")
{
    Participant p; p.name = n; p.email = mail; p.phone = "9876543210"; p.college = "GMU"; return p;
}

int main()
{
    std::string dir = (std::filesystem::temp_directory_path() / "evara_test_data").string();
    std::filesystem::remove_all(dir);
    std::string err;

    section("record serialization round trip and fixed sizes");
    {
        Event e = mkEvent("Tech Fest"); e.id = 7;
        Bytes b = EventTraits::toBytes(e);
        CHECK(b.size() == EVENT_RECORD_SIZE && b[0] == 1);
        Event r; CHECK(EventTraits::fromBytes(b, r));
        CHECK(r.id == 7 && r.name == "Tech Fest" && r.date == "2026-12-05" && r.capacity == 100 && r.pricePaise == 25000);
        Participant p = mkPart("Asha Rao"); p.id = 3;
        Bytes pb = ParticipantTraits::toBytes(p);
        Participant pr; CHECK(ParticipantTraits::fromBytes(pb, pr));
        CHECK(pr.id == 3 && pr.name == "Asha Rao" && pr.email == "a@b.com" && pr.college == "GMU");
        Participant longp = mkPart(std::string(60, 'x'));
        CHECK(ParticipantTraits::toBytes(longp).size() != pb.size());        // variable length
        Registration g; g.id = 9; g.participantId = 3; g.eventId = 7; g.ticketType = "VIP"; g.amountPaise = 50000;
        g.status = "Confirmed"; g.ticketId = makeTicketId(7, 9);
        Bytes gb = RegistrationTraits::toBytes(g);
        Registration gr; CHECK(gb.size() == REGISTRATION_RECORD_SIZE && RegistrationTraits::fromBytes(gb, gr));
        CHECK(gr.ticketId == "TKT-0007-000009" && gr.amountPaise == 50000 && gr.status == "Confirmed");
    }

    section("validation");
    {
        CHECK(!EventTraits::validate(mkEvent("")).empty());
        CHECK(!EventTraits::validate(mkEvent("X", "2026-02-30")).empty());
        CHECK(!EventTraits::validate(mkEvent("X", "05-12-2026")).empty());
        CHECK(!EventTraits::validate(mkEvent("X", "2026-12-05", 0)).empty());
        CHECK(!EventTraits::validate(mkEvent("X", "2026-12-05", 10, -1)).empty());
        CHECK(!EventTraits::validate(mkEvent(std::string(41, 'a'))).empty());
        CHECK(EventTraits::validate(mkEvent("OK")).empty());
        CHECK(isValidDate("2028-02-29") && !isValidDate("2027-02-29"));
        CHECK(!ParticipantTraits::validate(mkPart("A", "bad")).empty());
        CHECK(!ParticipantTraits::validate(mkPart("A", "a@b")).empty());
        Participant ph = mkPart("A"); ph.phone = "12345";
        CHECK(!ParticipantTraits::validate(ph).empty());
        ph.phone = "98765abcde";
        CHECK(!ParticipantTraits::validate(ph).empty());
        CHECK(ParticipantTraits::validate(mkPart("A")).empty());
    }

    section("CRUD on all three files + duplicate ids + missing records");
    {
        Database db(dir);
        CHECK(openAdmin(db, dir, err));
        Event e1 = mkEvent("Hackathon"), e2 = mkEvent("Robotics"), e3 = mkEvent("Seminar");
        CHECK(db.addEvent(e1, err) && e1.id == 1);
        CHECK(db.addEvent(e2, err) && e2.id == 2);
        CHECK(db.addEvent(e3, err) && e3.id == 3);
        Event bad = mkEvent("");
        CHECK(!db.addEvent(bad, err) && !err.empty());
        Event dup = mkEvent("Dup"); dup.id = 2;
        CHECK(!db.events.add(dup, err) && err.find("Duplicate") != std::string::npos);
        Event g; CHECK(db.events.get(2, g) && g.name == "Robotics");
        CHECK(!db.events.get(99, g));
        e2.name = "Robotics Workshop"; e2.capacity = 250;
        CHECK(db.updateEvent(e2, err));
        CHECK(db.events.get(2, g) && g.name == "Robotics Workshop" && g.capacity == 250);
        CHECK(db.events.findByPrefix("robotics").size() == 1);          // secondary index updated
        CHECK(db.events.findByPrefix("robotics w").size() == 1);
        Event missing = mkEvent("Nope"); missing.id = 77;
        CHECK(!db.updateEvent(missing, err));
        CHECK(db.deleteEvent(3, err));
        CHECK(!db.events.get(3, g) && !db.deleteEvent(3, err));
        CHECK(db.events.count() == 2 && db.events.scanAll().size() == 2);

        Participant p1 = mkPart("Asha Rao", "asha@x.com"), p2 = mkPart("Ravi Kumar", "ravi@x.com");
        CHECK(db.addParticipant(p1, err) && db.addParticipant(p2, err) && p2.id == 2);
        p1.name = "Asha Rao-Shetty with a much longer name";               // different length -> record moves
        CHECK(db.updateParticipant(p1, err));
        Participant pg; CHECK(db.participants.get(1, pg) && pg.name == p1.name);
        CHECK(db.participants.findByPrefix("asha").size() == 1);
        CHECK(db.participants.scanAll().size() == 2);                      // old copy is marked deleted, not listed

        Registration r;
        CHECK(db.registerParticipant(1, 1, "VIP", "Confirmed", r, err));
        CHECK(r.id == 1 && r.ticketId == "TKT-0001-000001" && r.amountPaise == 50000);
        CHECK(!db.registerParticipant(1, 1, "Standard", "Confirmed", r, err));    // same person twice
        CHECK(!db.registerParticipant(9, 1, "Standard", "Confirmed", r, err));    // missing participant
        CHECK(!db.registerParticipant(1, 9, "Standard", "Confirmed", r, err));    // missing event
        CHECK(!db.registerParticipant(1, 2, "Gold", "Confirmed", r, err));        // bad ticket type
        CHECK(db.registerParticipant(2, 1, "Student", "Pending", r, err) && r.amountPaise == 12500);
        CHECK(!db.deleteEvent(1, err));                                           // has registrations
        CHECK(!db.deleteParticipant(1, err));
        CHECK(db.setRegistrationStatus(1, "Cancelled", err));
        CHECK(db.registerParticipant(1, 1, "Standard", "Confirmed", r, err));     // allowed again after cancel
        Event small = mkEvent("Tiny", "2026-12-06", 1, 0);
        CHECK(db.addEvent(small, err));
        CHECK(db.registerParticipant(1, small.id, "Standard", "Confirmed", r, err));
        CHECK(!db.registerParticipant(2, small.id, "Standard", "Confirmed", r, err) && err.find("full") != std::string::npos);
        std::vector<std::string> rep;
        CHECK(db.verifyAll(rep));
    }

    section("persistence after closing and reopening + index files");
    {
        Database db(dir);
        CHECK(openAdmin(db, dir, err));
        CHECK(db.openNotes[0].find("loaded") != std::string::npos);        // indexes loaded, not rebuilt
        CHECK(db.events.count() == 3 && db.participants.count() == 2 && db.registrations.count() == 4);
        Event g; CHECK(db.events.get(2, g) && g.name == "Robotics Workshop");
        Event nx = mkEvent("After restart");
        CHECK(db.addEvent(nx, err) && nx.id == 5);                         // id counter survived the restart (id 3 was deleted, 4 used)
        std::vector<std::string> rep; CHECK(db.verifyAll(rep));
    }

    section("stale / missing index detection and rebuild");
    {
        std::filesystem::remove(dir + "/events.pidx");                     // index file lost
        { Database db(dir); CHECK(openAdmin(db, dir, err)); CHECK(db.openNotes[0].find("rebuilt") != std::string::npos);
          std::vector<std::string> rep; CHECK(db.verifyAll(rep)); CHECK(db.events.count() == 4); }
        { std::ofstream o(dir + "/events.dat", std::ios::binary | std::ios::app);       // data file changed behind the index
          Bytes b = EventTraits::toBytes([] { Event e = mkEvent("Sneaky"); e.id = 50; return e; }());
          o.write(reinterpret_cast<char *>(b.data()), (std::streamsize)b.size()); }
        { Database db(dir); CHECK(openAdmin(db, dir, err)); CHECK(db.openNotes[0].find("rebuilt") != std::string::npos);
          Event g; CHECK(db.events.get(50, g) && g.name == "Sneaky"); }
        { std::ofstream o(dir + "/events.dat", std::ios::binary | std::ios::app); o.write("xyz", 3); }   // damaged file
        { Database db(dir); CHECK(!db.open(err) && !err.empty()); }
        // repair the damage so later tests continue
        { auto sz = std::filesystem::file_size(dir + "/events.dat"); std::filesystem::resize_file(dir + "/events.dat", sz - 3); }
        { std::ofstream o(dir + "/wrong.dat", std::ios::binary); o << "this is not an evara file at all"; }
    }

    section("empty files and missing data folder");
    {
        std::string d2 = (std::filesystem::temp_directory_path() / "evara_test_empty" / "nested").string();
        std::filesystem::remove_all(std::filesystem::temp_directory_path() / "evara_test_empty");
        Database db(d2);
        CHECK(openAdmin(db, d2, err));
        CHECK(db.events.count() == 0 && db.events.scanAll().empty());
        CHECK(db.sequentialAccess(Entity::Events, 10).ok);
        CHECK(db.table(Entity::Registrations).rows.empty());
        CHECK(std::filesystem::exists(d2 + "/events.dat"));
        MergeStats ms; CHECK(!externalSortRegistrations(db.registrations.file(), 3, d2 + "/tmp", ms, err));
        BufferRun br; CHECK(processRegistrationsBuffered(db.registrations.file(), 8, br, err) && br.records == 0);
    }

    section("sample data, file access methods");
    std::string dirS = (std::filesystem::temp_directory_path() / "evara_test_sample").string();
    std::filesystem::remove_all(dirS);
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        db.generateSample(8, 40, 120);
        CHECK(db.events.count() == 8 && db.participants.count() == 40);
        CHECK(db.registrations.count() == 120);
        std::vector<std::string> rep; CHECK(db.verifyAll(rep));
        AccessResult s = db.sequentialAccess(Entity::Events, 100);
        CHECK(s.ok && s.table.rows.size() == 8 && s.table.cols[0].name == "Offset");
        AccessResult d = db.directByRrn(Entity::Events, 2);
        CHECK(d.ok && d.table.rows[0][0] == "3");                      // RRN 2 holds id 3
        CHECK(!db.directByRrn(Entity::Events, 99).ok);
        CHECK(!db.directByRrn(Entity::Participants, 0).ok);
        AccessResult byId = db.directById(Entity::Registrations, 50);
        CHECK(byId.ok && byId.table.rows[0][0] == "50");
        CHECK(!db.directById(Entity::Participants, 9999).ok);
        AccessResult isq = db.indexedSequential(Entity::Participants, 10, 5);
        CHECK(isq.ok && isq.table.rows.size() == 5 && isq.table.rows[0][0] == "10" && isq.table.rows[4][0] == "14");
        CHECK(db.indexedSequential(Entity::Events, 100, 5).table.rows.empty());
        // multilevel index agrees with the primary index
        MultiLevelIndex ml; ml.build(db.registrations.primary().entries(), 8);
        CHECK(ml.levelCount() >= 2);
        bool allOk = true;
        for (size_t i = 0; i < db.registrations.primary().entries().size(); ++i) {
            const IndexEntry &en = db.registrations.primary().entries()[i];
            int64_t loc; size_t scanned; std::vector<std::string> trace;
            if (!ml.lookup(en.key, loc, scanned, trace) || loc != en.loc) allOk = false;
        }
        CHECK(allOk);
        int64_t loc; size_t sc; std::vector<std::string> tr;
        CHECK(!ml.lookup(99999, loc, sc, tr) && !ml.lookup(-5, loc, sc, tr));
        std::cout << "  multilevel index: " << ml.levelCount() << " levels for " << db.registrations.count() << " entries\n";
    }

    section("heap sort vs std::sort, linear vs binary search");
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        for (int c = 0; c < 3; ++c) {
            Entity en = (Entity)c;
            Table base = db.table(en);
            for (size_t col = 0; col < base.cols.size(); ++col) {
                for (int asc = 0; asc < 2; ++asc) {
                    Table t = base; SortStats st;
                    heapSortTable(t, (int)col, asc == 1, st);
                    CHECK(st.verified && t.rows.size() == base.rows.size());
                    Table ref = base;
                    bool numeric = base.cols[col].numeric;
                    std::stable_sort(ref.rows.begin(), ref.rows.end(), [&](const std::vector<std::string> &a, const std::vector<std::string> &b) {
                        int cc = compareCells(a[col], b[col], numeric);
                        if (cc != 0) return asc ? cc < 0 : cc > 0;
                        return compareCells(a[0], b[0], true) < 0; });
                    CHECK(t.rows == ref.rows);
                }
            }
        }
        Table ev = db.table(Entity::Registrations);
        SortStats st; heapSortTable(ev, 0, true, st);
        std::cout << "  heap sort of " << st.records << " registrations: " << st.comparisons << " comparisons, " << st.swaps << " swaps\n";
        // searches
        Table people = db.table(Entity::Participants);
        std::string key = people.rows[17][1];
        SearchStats lin = linearSearch(people, 1, key);
        CHECK(lin.found && lin.comparisons == people.rows.size());
        SearchStats unsorted = binarySearch(people, 1, key);
        CHECK(!unsorted.found && unsorted.note.find("Precondition failed") != std::string::npos);
        SortStats s2; heapSortTable(people, 1, true, s2);
        SearchStats bin = binarySearch(people, 1, key);
        CHECK(bin.found && bin.comparisons < lin.comparisons);
        CHECK(bin.hits.size() == lin.hits.size());
        SearchStats noKey = binarySearch(people, 1, "zzz nobody");
        CHECK(!noKey.found && !linearSearch(people, 1, "zzz nobody").found);
        Table byId = db.table(Entity::Registrations, true);
        SearchStats b2 = binarySearch(byId, 0, "77"), l2 = linearSearch(byId, 0, "77");
        CHECK(b2.found && l2.found && b2.hits[0] == l2.hits[0]);
        std::cout << "  search id 77 among " << byId.rows.size() << ": linear " << l2.comparisons << " comparisons, binary " << b2.comparisons << "\n";
    }

    section("file matching");
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        Table evs = db.table(Entity::Events), regs = db.table(Entity::Registrations);
        MatchResult m = matchTables(evs, 0, "E.", regs, 2, "R.");
        CHECK(m.matched == regs.rows.size() && m.rightUnmatched == 0);
        size_t regsPerEvent = 0;
        for (size_t i = 0; i < regs.rows.size(); ++i) if (regs.rows[i][2] == evs.rows[0][0]) ++regsPerEvent;
        size_t seen = 0;
        for (size_t i = 0; i < m.output.rows.size(); ++i) if (m.output.rows[i][0] == evs.rows[0][0]) ++seen;
        CHECK(seen == regsPerEvent);
        Table few = evs; few.rows.resize(3);                                // events 4..8 have no left record
        MatchResult m2 = matchTables(few, 0, "E.", regs, 2, "R.");
        CHECK(m2.rightUnmatched + m2.matched == regs.rows.size() && m2.rightUnmatched > 0);
        Table pars = db.table(Entity::Participants);
        MatchResult m3 = matchTables(pars, 0, "P.", regs, 1, "R.");
        CHECK(m3.matched == regs.rows.size());
        std::cout << "  matching: " << m.matched << " matched, " << m.leftUnmatched << " events without registrations, "
                  << m.comparisons << " merge comparisons\n";
    }

    section("buffer processing");
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        size_t made = db.generateRegistrations(3000);
        CHECK(made > 2900);
        BufferRun one, big, mid; 
        CHECK(processRegistrationsBuffered(db.registrations.file(), 1, one, err));
        CHECK(processRegistrationsBuffered(db.registrations.file(), 64, mid, err));
        CHECK(processRegistrationsBuffered(db.registrations.file(), 512, big, err));
        CHECK(one.records == db.registrations.count() && mid.records == one.records && big.records == one.records);
        CHECK(one.confirmedPaise == mid.confirmedPaise && mid.confirmedPaise == big.confirmedPaise);
        CHECK(one.readCalls == one.records && mid.readCalls == mid.batches && big.readCalls < mid.readCalls && mid.readCalls < one.readCalls);
        CHECK(mid.batches == (size_t)((db.registrations.file().slotCount() + 63) / 64));
        std::cout << "  " << one.records << " records: unbuffered " << one.readCalls << " reads (" << one.millis << " ms), buffer 64 -> "
                  << mid.readCalls << " reads (" << mid.millis << " ms), buffer 512 -> " << big.readCalls << " reads (" << big.millis << " ms)\n";
        std::vector<std::string> rep; CHECK(db.verifyAll(rep));
    }

    section("external sort and multi-way merge");
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        size_t total = db.registrations.count();
        for (size_t k : {2u, 3u, 5u, 8u}) {
            MergeStats ms;
            CHECK(externalSortRegistrations(db.registrations.file(), k, dirS + "/tmp", ms, err));
            CHECK(ms.runs == k && ms.totalRecords == total && ms.outputRecords == total);
            CHECK(ms.sortedOk && ms.countOk);
            size_t sum = 0; for (size_t i = 0; i < ms.runSizes.size(); ++i) sum += ms.runSizes[i];
            CHECK(sum == total);
            std::cout << "  k=" << k << ": " << ms.runs << " runs, " << ms.sortComparisons << " sort comparisons, "
                      << ms.mergeComparisons << " merge comparisons, sorted=" << ms.sortedOk << "\n";
        }
        std::vector<Registration> prev = readRawRegistrations(dirS + "/tmp/registrations_sorted.dat", 5);
        CHECK(prev.size() == 5 && prev[0].eventId <= prev[4].eventId);
    }

    section("B-Tree and B+ Tree against std::map");
    {
        std::mt19937 rng(42);
        for (int param : {2, 3, 5}) {
            BTree bt(param); BPlusTree bp(param + 2);
            std::map<int, long long> ref;
            for (int i = 0; i < 4000; ++i) {
                int k = (int)(rng() % 10000) + 1;
                bool newKey = ref.find(k) == ref.end();
                bool a = bt.insert(k, (long long)k * 10), b = bp.insert(k, (long long)k * 10);
                CHECK(a == newKey && b == newKey);
                if (newKey) ref[k] = (long long)k * 10;
            }
            CHECK(bt.size() == ref.size() && bp.size() == ref.size());
            bool ok = true;
            for (auto &kv : ref) {
                int64_t v; int visits;
                if (!bt.search(kv.first, v, visits) || v != kv.second) ok = false;
                if (!bp.search(kv.first, v, visits) || v != kv.second) ok = false;
            }
            CHECK(ok);
            int64_t v; int visits;
            CHECK(!bt.search(0, v, visits) && !bp.search(20000, v, visits));
            std::vector<int32_t> in = bt.inorder(), refKeys;
            for (auto &kv : ref) refKeys.push_back(kv.first);
            CHECK(in == refKeys);
            int leaves; auto rs = bp.rangeScan(2000, 2500, leaves);
            size_t expect = 0; for (auto &kv : ref) if (kv.first >= 2000 && kv.first <= 2500) ++expect;
            CHECK(rs.size() == expect && leaves >= 1);
            for (size_t i = 1; i < rs.size(); ++i) CHECK(rs[i - 1].first < rs[i].first);
            CHECK(bt.height() >= 2 && bp.height() >= 2 && !bt.levels().empty() && !bp.leafChain().empty());
            std::cout << "  param " << param << ": B-Tree(t=" << param << ") height " << bt.height() << ", " << bt.nodeCount() << " nodes; B+Tree(order "
                      << param + 2 << ") height " << bp.height() << ", " << bp.nodeCount() << " nodes\n";
        }
        BTree small(2); for (int k : {10, 20, 5, 6, 12, 30, 7, 17}) small.insert(k, k);
        for (auto &l : small.levels()) std::cout << "  B-Tree level: " << l << "\n";
        BPlusTree sp(4); for (int k : {10, 20, 5, 6, 12, 30, 7, 17}) sp.insert(k, k);
        for (auto &l : sp.levels()) std::cout << "  B+Tree level: " << l << "\n";
        std::cout << "  B+Tree leaves: " << sp.leafChain() << "\n";
    }

    section("deleted records, compaction, restart");
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        std::vector<Registration> regs = db.registrations.scanAll();
        size_t before = regs.size();
        for (size_t i = 0; i < 200; ++i) CHECK(db.deleteRegistration(regs[i * 3].id, err));
        CHECK(db.registrations.count() == before - 200);
        CHECK(db.registrations.scanAll().size() == before - 200);
        std::vector<std::string> rep; CHECK(db.verifyAll(rep));
        int64_t slots, del; db.registrations.slotStats(slots, del);
        CHECK(del == 200 && slots == db.registrations.file().slotCount());
        int64_t sizeBefore = db.registrations.file().fileSize();
        CHECK(db.compactAll(err));
        CHECK(db.registrations.file().fileSize() < sizeBefore);
        CHECK(db.registrations.count() == before - 200);
        CHECK(db.verifyAll(rep));
        db.registrations.slotStats(slots, del); CHECK(del == 0);
        Registration r; CHECK(db.registrations.get(regs[1].id, r) && r.ticketId == regs[1].ticketId);
    }
    {
        Database db(dirS);
        CHECK(openAdmin(db, dirS, err));
        CHECK(db.openNotes[2].find("loaded") != std::string::npos);
        std::vector<std::string> rep; CHECK(db.verifyAll(rep));
        std::vector<FileStat> fs = db.fileStats();
        CHECK(fs.size() == 5 && fs[2].active == (int64_t)db.registrations.count() && fs[2].bytes > 0 && fs[2].indexBytes > 0);
        CHECK(!db.recentActivity(5).empty());
    }


    // ======================================================================================
    //  VERSION 2 TESTS: security, payments, student service, compatibility, several programs
    // ======================================================================================
    const std::string FUTURE = "2099-12-31", PAST = "2001-01-01";
    auto freshDir = [](const std::string &name) {
        std::string d = (std::filesystem::temp_directory_path() / name).string();
        std::filesystem::remove_all(d);
        return d;
    };
    auto mkEv = [&](Database &db, const std::string &name, int cap, int price, const std::string &cat, const std::string &date = "2099-12-31") {
        Event e; e.name = name; e.date = date; e.venue = "Hall"; e.capacity = cap; e.pricePaise = price;
        EventInfo i; i.category = cat; i.description = "About " + name;
        std::string er; db.addEvent(e, i, er); return e.id;
    };
    auto details = [](const std::string &n, const std::string &mail, const std::string &ph = "9876543210") {
        StudentDetails d; d.name = n; d.email = mail; d.phone = ph; d.college = "GMU"; return d;
    };

    section("crypto: SHA-256 and PBKDF2 against published test vectors");
    {
        using namespace evara::crypto;
        CHECK(toHex(sha256(ByteVec{'a', 'b', 'c'})) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
        ByteVec salt{'s', 'a', 'l', 't'};
        CHECK(toHex(pbkdf2Sha256("password", salt, 1, 32)) == "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
        CHECK(toHex(pbkdf2Sha256("password", salt, 2, 32)) == "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
        CHECK(toHex(pbkdf2Sha256("password", salt, 4096, 32)) == "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
        CHECK(randomBytes(16) != randomBytes(16));
    }

    section("admin authentication, password file and lock-out");
    {
        std::string d = freshDir("evara_t_auth");
        std::filesystem::create_directories(d);
        Auth a(d); a.setFailureDelayMs(0);
        std::string msg;
        CHECK(!a.isConfigured() && !a.login("anything1", msg) && msg.find("not been set up") != std::string::npos);
        CHECK(!a.setPassword("", "short1", msg));                       // too short
        CHECK(!a.setPassword("", "onlyletters", msg));                  // no digit
        CHECK(a.setPassword("", "Secret123", msg) && a.isConfigured());
        { std::ifstream f(d + "/admin.auth", std::ios::binary); std::string all((std::istreambuf_iterator<char>(f)), {});
          CHECK(all.size() == 60 && all.find("Secret123") == std::string::npos); }        // only salt + hash on disk
        CHECK(!a.setPassword("wrong", "NewSecret456", msg));            // cannot change without the old password
        CHECK(a.setPassword("Secret123", "NewSecret456", msg));
        CHECK(!a.login("Secret123", msg));                              // old password no longer works
        std::shared_ptr<AdminSession> s = a.login("NewSecret456", msg);
        CHECK(s && s->valid());
        for (int i = 0; i < 5; ++i) a.login("bad" + std::to_string(i), msg);
        CHECK(!a.login("NewSecret456", msg) && msg.find("Too many") != std::string::npos);   // locked even for the right password
        Auth again(d); again.setFailureDelayMs(0);                      // a restart does not reset the lock-out
        CHECK(!again.login("NewSecret456", msg) && again.lockedSecondsLeft() > 0);
        std::filesystem::remove(d + "/admin.attempts");
        CHECK(again.login("NewSecret456", msg) != nullptr);
    }

    section("permissions: a student-level database refuses every administrator operation");
    {
        std::string d = freshDir("evara_t_roles");
        { Database admin(d); CHECK(openAdmin(admin, d, err)); mkEv(admin, "Seed", 10, 1000, "Technical"); admin.generateSample(2, 5, 5); }
        Database db(d);
        CHECK(db.open(err) && !db.isAdmin());
        Event e = mkEvent("Hacked"); size_t before = db.events.count();
        CHECK(!db.addEvent(e, err) && err.find("Not authorized") != std::string::npos);
        CHECK(!db.updateEvent(e, err) && !db.deleteEvent(1, err));
        Participant p = mkPart("X"); CHECK(!db.addParticipant(p, err) && !db.updateParticipant(p, err) && !db.deleteParticipant(1, err));
        Registration r; CHECK(!db.registerParticipant(1, 1, "VIP", "Confirmed", r, err));
        CHECK(!db.setRegistrationStatus(1, "Cancelled", err) && !db.deleteRegistration(1, err));
        CHECK(!db.compactAll(err));
        std::vector<std::string> rep; CHECK(!db.verifyAll(rep) && !db.integrityReport(rep));
        db.generateSample(3, 3, 3); CHECK(db.generateRegistrations(5) == 0 && db.events.count() == before);
        CHECK(db.table(Entity::Participants).rows.empty() && db.table(Entity::Registrations).rows.empty());
        CHECK(db.fileStats().empty() && db.recentActivity(10).empty() && db.results().empty());
        CHECK(db.eventStats().empty() && db.paymentsTable().rows.empty() && db.revenueSummary().confirmed == 0);
        CHECK(!db.sequentialAccess(Entity::Participants, 5).ok && !db.directById(Entity::Participants, 1).ok);
        CHECK(!db.directByRrn(Entity::Events, 0).ok && !db.indexedSequential(Entity::Events, 1, 3).ok);
        db.elevate(nullptr); CHECK(!db.isAdmin());                       // no session, no rights
        Auth au(d); au.setFailureDelayMs(0); std::string m;
        CHECK(!au.login("wrong-password1", m)); CHECK(!db.isAdmin());
        db.elevate(au.login("Test1234pass", m)); CHECK(db.isAdmin() && db.addEvent(e, err));      // password created by openAdmin above
        db.dropAdmin(); CHECK(!db.isAdmin() && !db.deleteEvent(e.id, err));
    }

    section("compatibility: data from version 1 (no eventinfo / payments / admin files) still works");
    {
        std::string d = freshDir("evara_t_legacy");
        { Database a(d); CHECK(openAdmin(a, d, err)); a.generateSample(8, 40, 120); }
        for (const char *f : {"eventinfo.dat", "eventinfo.pidx", "eventinfo.sidx", "payments.dat", "payments.pidx", "payments.sidx"})
            std::filesystem::remove(d + "/" + f);                       // what a version-1 data folder looks like
        auto readAll = [](const std::string &path) { std::ifstream f(path, std::ios::binary); return std::string((std::istreambuf_iterator<char>(f)), {}); };
        std::string ev0 = readAll(d + "/events.dat"), pa0 = readAll(d + "/participants.dat"), rg0 = readAll(d + "/registrations.dat");
        Database db(d);
        CHECK(db.open(err));
        CHECK(db.events.count() == 8 && db.participants.count() == 40 && db.registrations.count() == 120);
        CHECK(readAll(d + "/events.dat") == ev0 && readAll(d + "/participants.dat") == pa0 && readAll(d + "/registrations.dat") == rg0);
        CHECK(db.infoFor(1).category == "General" && db.eventInfo.count() == 0);
        StudentService svc(db);
        CHECK(svc.browseEvents(EventQuery()).size() == 8);              // sample events are in the future (Nov / Dec 2026)
        CHECK(readAll(d + "/events.dat") == ev0);                       // browsing never writes
        std::filesystem::remove(d + "/events.pidx");                    // old index file missing -> rebuilt, data untouched
        Database db2(d); CHECK(db2.open(err) && db2.openNotes[0].find("rebuilt") != std::string::npos);
        CHECK(readAll(d + "/events.dat") == ev0);
    }

    section("student flow: browse, filters, registration, capacity, duplicates");
    std::string dS2 = freshDir("evara_t_student");
    int e1, e2, e3, e4 = 0; (void)e4;
    {
        Database admin(dS2); CHECK(openAdmin(admin, dS2, err));
        e1 = mkEv(admin, "Hack Night", 2, 50000, "Technical");
        e2 = mkEv(admin, "City Marathon", 100, 20000, "Sports");
        e3 = mkEv(admin, "Old Fest", 50, 10000, "Cultural", PAST);
        e4 = mkEv(admin, "Free Talk", 50, 0, "Seminar");
        Event legacy; legacy.name = "No Details"; legacy.date = FUTURE; legacy.venue = "Hall"; legacy.capacity = 5; legacy.pricePaise = 100;
        CHECK(admin.events.add(legacy, err));                           // an event without details record
    }
    {
        Database db(dS2); CHECK(db.open(err));
        StudentService svc(db);
        EventQuery q;
        CHECK(svc.browseEvents(q).size() == 4);                         // the past event is hidden
        q.category = "Sports"; CHECK(svc.browseEvents(q).size() == 1 && svc.browseEvents(q)[0].event.id == e2);
        q.category = "General"; CHECK(svc.browseEvents(q).size() == 1 && svc.browseEvents(q)[0].event.name == "No Details");
        q = EventQuery(); q.text = "marathon"; CHECK(svc.browseEvents(q).size() == 1);
        q.text = "about hack"; CHECK(svc.browseEvents(q).size() == 1);   // searches the description too
        q = EventQuery(); q.sort = EventQuery::ByPrice;
        std::vector<EventView> byPrice = svc.browseEvents(q);
        bool ordered = true; for (size_t i = 1; i < byPrice.size(); ++i) if (byPrice[i - 1].event.pricePaise > byPrice[i].event.pricePaise) ordered = false;
        CHECK(ordered && byPrice.size() == 4);
        q.sort = EventQuery::ByName; std::vector<EventView> byName = svc.browseEvents(q);
        CHECK(byName[0].event.name == "City Marathon");

        CHECK(!StudentService::validateDetails(details("", "a@b.com")).empty());
        CHECK(!StudentService::validateDetails(details("Asha", "not-an-email")).empty());
        CHECK(!StudentService::validateDetails(details("Asha", "a@b.com", "123")).empty());
        StudentDetails noCollege = details("Asha", "a@b.com"); noCollege.college = "";
        CHECK(!StudentService::validateDetails(noCollege).empty());
        CHECK(StudentService::validateDetails(details("Asha Rao", "asha@x.com")).empty());

        int32_t paise = 0;
        CHECK(svc.amountFor(e1, "VIP", paise, err) && paise == 100000);
        CHECK(svc.amountFor(e1, "Student", paise, err) && paise == 25000);
        CHECK(!svc.amountFor(e1, "Gold", paise, err) && !svc.amountFor(9999, "VIP", paise, err));

        Registration a, b, c;
        CHECK(!svc.beginRegistration(details("", "z@x.com"), e1, "Standard", a, err));
        CHECK(!svc.beginRegistration(details("Asha Rao", "asha@x.com"), e3, "Standard", a, err) && err.find("closed") != std::string::npos);   // past
        CHECK(!svc.beginRegistration(details("Asha Rao", "asha@x.com"), e1, "Gold", a, err));
        CHECK(svc.beginRegistration(details("Asha Rao", "asha@x.com"), e1, "Standard", a, err));
        CHECK(a.status == "Pending" && a.ticketId.empty() && a.amountPaise == 50000);       // no ticket before payment
        CHECK(!svc.beginRegistration(details("Asha Rao", "ASHA@x.com"), e1, "VIP", a, err) && err.find("already have") != std::string::npos);   // duplicate (email case ignored)
        CHECK(!svc.beginRegistration(details("Imposter", "asha@x.com", "9000000000"), e2, "Standard", a, err));   // same email, other phone
        size_t peopleBefore = db.participants.count();
        CHECK(svc.beginRegistration(details("Asha Rao", "asha@x.com"), e2, "Student", c, err));    // same person, other event: participant reused
        CHECK(db.participants.count() == peopleBefore);
        CHECK(svc.beginRegistration(details("Ravi Kumar", "ravi@x.com", "9111111111"), e1, "Standard", b, err));
        Registration late;
        CHECK(!svc.beginRegistration(details("Meena Patil", "meena@x.com", "9222222222"), e1, "Standard", late, err) && err.find("sold out") != std::string::npos);   // capacity 2 reached by two PENDING holds
        CHECK(db.participants.count() == peopleBefore + 1);             // a refused registration created no participant
        EventView ev; CHECK(svc.eventView(e1, ev) && ev.seatsLeft == 0 && ev.seatsTaken == 2);
        q = EventQuery(); q.onlyAvailable = true; CHECK(svc.browseEvents(q).size() == 3);

        section("student flow: simulated payment, tickets, ownership, cancellation");
        int32_t pidA = 0, pidB = 0; std::string m;
        CHECK(svc.verify("asha@x.com", "9876543210", pidA, m) && svc.verify("ravi@x.com", "9111111111", pidB, m));
        Payment pay; Registration upd;
        CHECK(svc.pay(pidA, a.id, "CARD-SIM", PayOutcome::Failed, pay, upd, err));
        CHECK(pay.status == "Failed" && upd.status == "Pending" && upd.ticketId.empty());
        CHECK(svc.pay(pidA, a.id, "UPI-SIM", PayOutcome::Cancelled, pay, upd, err) && pay.status == "Cancelled");
        { Registration now; CHECK(db.registrations.get(a.id, now) && now.status == "Pending" && now.ticketId.empty()); }
        TicketView t; CHECK(!svc.ticket(pidA, a.id, t, err) && err.find("not been completed") != std::string::npos);
        CHECK(!svc.pay(pidB, a.id, "UPI-SIM", PayOutcome::Success, pay, upd, err));               // B cannot pay for A
        CHECK(!svc.cancel(pidB, a.id, err));                                                       // B cannot cancel A's registration
        CHECK(!svc.pay(pidA, a.id, "BITCOIN", PayOutcome::Success, pay, upd, err));               // unknown method
        CHECK(svc.pay(pidA, a.id, "UPI-SIM", PayOutcome::Success, pay, upd, err));
        CHECK(pay.status == "Success" && pay.amountPaise == 50000 && upd.status == "Confirmed" && upd.ticketId == makeTicketId(e1, a.id));
        CHECK(!svc.pay(pidA, a.id, "UPI-SIM", PayOutcome::Success, pay, upd, err) && err.find("already paid") != std::string::npos);
        CHECK(svc.ticket(pidA, a.id, t, err) && t.valid && t.paymentReference == pay.reference && t.person.name == "Asha Rao");
        CHECK(!svc.ticket(pidB, a.id, t, err));                                                    // not B's ticket
        std::vector<MyRegistration> mine = svc.myRegistrations(pidA);
        CHECK(mine.size() == 2);
        bool sawPaid = false; for (auto &x : mine) if (x.reg.id == a.id && x.paymentText == "Paid") sawPaid = true;
        CHECK(sawPaid && svc.myRegistrations(pidB).size() == 1);

        CHECK(svc.cancel(pidA, a.id, err));                                                         // cancelling a paid registration
        CHECK(!svc.ticket(pidA, a.id, t, err) && err.find("void") != std::string::npos);          // ticket is void
        CHECK(!svc.cancel(pidA, a.id, err));                                                        // already cancelled
        CHECK(!svc.pay(pidA, a.id, "UPI-SIM", PayOutcome::Success, pay, upd, err));
        { MyRegistration x; CHECK(svc.myRegistration(pidA, a.id, x) && x.reg.status == "Cancelled" && x.paymentText.find("Refunded") != std::string::npos); }
        CHECK(svc.eventView(e1, ev) && ev.seatsLeft == 1);                                          // the seat was released
        CHECK(svc.beginRegistration(details("Meena Patil", "meena@x.com", "9222222222"), e1, "Standard", late, err));   // and can be taken again
        CHECK(svc.beginRegistration(details("Asha Rao", "asha@x.com"), e1, "Standard", a, err) == false);                // sold out again

        section("student verification: wrong details and attempt limit");
        int32_t x = 0;
        CHECK(!svc.verify("asha@x.com", "0000000000", x, m) && !svc.verify("nobody@x.com", "9876543210", x, m));
        CHECK(m.find("do not match") != std::string::npos);
        for (int i = 0; i < 4; ++i) svc.verify("asha@x.com", "1111111111", x, m);
        CHECK(!svc.verify("asha@x.com", "9876543210", x, m) && m.find("Too many") != std::string::npos);   // even the right phone is refused while locked
        StudentService other(db); CHECK(other.verify("asha@x.com", "9876543210", x, m));
    }

    section("administrator sees student data; payments, statistics and consistency");
    {
        Database admin(dS2); CHECK(openAdmin(admin, dS2, err));
        Table regs = admin.table(Entity::Registrations);
        CHECK(regs.rows.size() == 4);
        RevenueSummary rs = admin.revenueSummary();
        CHECK(rs.confirmed == 0 && rs.pending == 3 && rs.cancelled == 1 && rs.revenuePaise == 0);
        CHECK(rs.paymentsSuccess == 1 && rs.paymentsFailed == 1 && rs.paymentsCancelled == 1 && rs.paymentsRefunded == 1);
        CHECK(rs.refundedPaise == 50000);
        Table pt = admin.paymentsTable(); CHECK(pt.rows.size() == 4);
        std::vector<std::string> rep;
        CHECK(admin.integrityReport(rep));
        CHECK(admin.verifyAll(rep));
        // administrator transitions
        std::vector<Registration> all = admin.registrations.scanAll();
        int32_t pendingId = 0, cancelledId = 0;
        for (auto &r : all) { if (r.status == "Pending" && !pendingId) pendingId = r.id; if (r.status == "Cancelled") cancelledId = r.id; }
        CHECK(admin.setRegistrationStatus(pendingId, "Confirmed", err));
        Registration r; CHECK(admin.registrations.get(pendingId, r) && r.status == "Confirmed" && !r.ticketId.empty());
        CHECK(admin.paymentsTable().rows.size() == 5);                  // an OFFLINE payment record was created
        CHECK(!admin.setRegistrationStatus(cancelledId, "Confirmed", err));      // cancelled stays cancelled
        rs = admin.revenueSummary(); CHECK(rs.confirmed == 1 && rs.revenuePaise == r.amountPaise);
        std::vector<EventStat> es = admin.eventStats();
        int64_t sum = 0; for (auto &s : es) sum += s.revenuePaise;
        CHECK(sum == rs.revenuePaise);
        Event ev1; CHECK(admin.events.get(e1, ev1));
        ev1.capacity = 1;
        CHECK(!admin.updateEvent(ev1, err) && err.find("seats already taken") != std::string::npos);   // cannot shrink below taken seats
        CHECK(admin.deleteRegistration(cancelledId, err));
        CHECK(!admin.deleteEvent(e1, err));                              // still has registrations
        CHECK(admin.integrityReport(rep));
    }

    section("persistence: student data survives a restart; indexes still consistent");
    {
        Database admin(dS2); CHECK(openAdmin(admin, dS2, err));
        CHECK(admin.openNotes[2].find("loaded") != std::string::npos && admin.openNotes[4].find("loaded") != std::string::npos);
        CHECK(admin.registrations.count() == 3 && admin.payments.count() == 5);
        std::vector<std::string> rep; CHECK(admin.verifyAll(rep) && admin.integrityReport(rep));
        StudentService svc(admin); int32_t pid = 0; std::string m;
        CHECK(svc.verify("ravi@x.com", "9111111111", pid, m) && svc.myRegistrations(pid).size() == 1);
    }

    section("two programs at the same time: shared data, locking, last seat");
    {
        std::string d = freshDir("evara_t_multi");
        Database adminA(d); CHECK(openAdmin(adminA, d, err));
        int hot = mkEv(adminA, "Last Seat Show", 1, 10000, "Cultural");
        Database s1(d), s2(d);
        CHECK(s1.open(err) && s2.open(err));
        StudentService v1(s1), v2(s2);
        int fresh = mkEv(adminA, "Added Later", 10, 0, "Seminar");       // admin adds an event after both students started
        bool seen = false; for (auto &v : v1.browseEvents(EventQuery())) if (v.event.id == fresh) seen = true;
        CHECK(seen);                                                     // student window sees the admin's new event
        Registration r1, r2;
        CHECK(v1.beginRegistration(details("First Student", "first@x.com", "9000000001"), hot, "Standard", r1, err));
        // s2 still holds an old picture of the files; the lock + refresh must stop it from taking the same seat
        CHECK(!v2.beginRegistration(details("Second Student", "second@x.com", "9000000002"), hot, "Standard", r2, err) && err.find("sold out") != std::string::npos);
        CHECK(adminA.table(Entity::Registrations).rows.size() == 1);    // admin sees the student's registration without restarting
        CHECK(adminA.table(Entity::Participants).rows.size() == 1);
        std::vector<std::string> rep;
        CHECK(adminA.verifyAll(rep) && adminA.integrityReport(rep));
        { FileLock other(d); CHECK(other.tryAcquire(100));               // somebody else holds the lock ...
          Registration r3; CHECK(!v2.beginRegistration(details("Third", "third@x.com", "9000000003"), fresh, "Standard", r3, err) && err.find("busy") != std::string::npos);
          other.release(); }
        Registration r4; CHECK(v2.beginRegistration(details("Third", "third@x.com", "9000000003"), fresh, "Standard", r4, err));   // ... and lets go
        std::filesystem::create_directories(d + "/.lock");               // a stale lock left by a crashed program
        std::filesystem::last_write_time(d + "/.lock", std::filesystem::file_time_type::clock::now() - std::chrono::seconds(120));
        Registration r5; CHECK(v1.beginRegistration(details("Fourth", "fourth@x.com", "9000000004"), fresh, "Standard", r5, err));
        CHECK(adminA.verifyAll(rep) && adminA.integrityReport(rep));
        CHECK(!std::filesystem::exists(d + "/.lock"));
    }

    section("larger data with the new rules");
    {
        std::string d = freshDir("evara_t_big");
        Database db(d); CHECK(openAdmin(db, d, err));
        db.generateSample(8, 500, 100);                                  // 500 participants so that thousands of unique pairs exist
        CHECK(db.generateRegistrations(2000) > 1900);
        std::vector<std::string> rep; CHECK(db.verifyAll(rep) && db.integrityReport(rep));
        CHECK(db.payments.count() > 1000);
        RevenueSummary rs = db.revenueSummary(); CHECK(rs.confirmed > 1000 && rs.revenuePaise > 0);
        std::vector<EventStat> es = db.eventStats(); int64_t sum = 0; for (auto &s : es) { sum += s.revenuePaise; CHECK(s.seatsLeft >= 0); }
        CHECK(sum == rs.revenuePaise);
        StudentService svc(db); EventQuery q; q.onlyAvailable = true;
        CHECK(!svc.browseEvents(q).empty());
    }

    std::cout << "\n=========== " << g_pass << " checks passed, " << g_fail << " failed ===========\n";
    std::filesystem::remove_all(dir);
    std::filesystem::remove_all(dirS);
    for (const char *n : {"evara_t_auth", "evara_t_roles", "evara_t_legacy", "evara_t_student", "evara_t_multi", "evara_t_big"})
        std::filesystem::remove_all(std::filesystem::temp_directory_path() / n);
    std::filesystem::remove_all(std::filesystem::temp_directory_path() / "evara_test_empty");
    return g_fail == 0 ? 0 : 1;
}
