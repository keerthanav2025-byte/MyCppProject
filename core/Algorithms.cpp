#include "Algorithms.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <queue>

namespace evara {

int compareCells(const std::string &a, const std::string &b, bool numeric)
{
    if (numeric) {
        double x = std::atof(a.c_str()), y = std::atof(b.c_str());
        return x < y ? -1 : (x > y ? 1 : 0);
    }
    std::string x = toLower(a), y = toLower(b);
    return x < y ? -1 : (x > y ? 1 : 0);
}

// ---------------------------------------------------------------- sorting
namespace {
struct RowLess {
    int col;
    bool numeric;
    bool asc;
    bool operator()(const std::vector<std::string> &a, const std::vector<std::string> &b) const
    {
        int c = compareCells(a[static_cast<size_t>(col)], b[static_cast<size_t>(col)], numeric);
        if (c != 0) return asc ? c < 0 : c > 0;
        return compareCells(a[0], b[0], true) < 0;           // tie-break: id ascending
    }
};
} // namespace

void heapSortTable(Table &t, int col, bool ascending, SortStats &st)
{
    st = SortStats();
    RowLess less = {col, t.cols[static_cast<size_t>(col)].numeric, ascending};
    heapSort(t.rows, less, st);
    st.verified = isSortedBy(t, col, ascending);
}

bool isSortedBy(const Table &t, int col, bool ascending)
{
    bool numeric = t.cols[static_cast<size_t>(col)].numeric;
    for (size_t i = 1; i < t.rows.size(); ++i) {
        int c = compareCells(t.rows[i - 1][static_cast<size_t>(col)], t.rows[i][static_cast<size_t>(col)], numeric);
        if (ascending ? c > 0 : c < 0) return false;
    }
    return true;
}

// ---------------------------------------------------------------- search
SearchStats linearSearch(const Table &t, int col, const std::string &key)
{
    SearchStats s;
    s.method = "Linear search";
    bool numeric = t.cols[static_cast<size_t>(col)].numeric;
    for (size_t i = 0; i < t.rows.size(); ++i) {           // every row is examined
        ++s.comparisons;
        if (compareCells(t.rows[i][static_cast<size_t>(col)], key, numeric) == 0) s.hits.push_back(i);
    }
    s.found = !s.hits.empty();
    s.note = "Scanned all " + std::to_string(t.rows.size()) + " rows from the top.";
    return s;
}

SearchStats binarySearch(const Table &t, int col, const std::string &key)
{
    SearchStats s;
    s.method = "Binary search";
    bool numeric = t.cols[static_cast<size_t>(col)].numeric;
    if (!isSortedBy(t, col, true)) {
        s.note = "Precondition failed: the data is not sorted ascending by this field, so binary search was not run.";
        return s;
    }
    size_t lo = 0, hi = t.rows.size();                      // search in [lo, hi)
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        ++s.comparisons;
        if (compareCells(t.rows[mid][static_cast<size_t>(col)], key, numeric) < 0) lo = mid + 1;
        else hi = mid;
    }
    // lo = first row whose value >= key; collect all equal rows after it
    while (lo < t.rows.size()) {
        ++s.comparisons;
        if (compareCells(t.rows[lo][static_cast<size_t>(col)], key, numeric) != 0) break;
        s.hits.push_back(lo);
        ++lo;
    }
    s.found = !s.hits.empty();
    s.note = "Precondition satisfied: data sorted ascending by this field.";
    return s;
}

// -------------------------------------------------------------- matching
MatchResult matchTables(const Table &left, int leftCol, const std::string &leftPrefix,
                        const Table &right, int rightCol, const std::string &rightPrefix)
{
    MatchResult m;
    Table L = left, R = right;
    heapSortTable(L, leftCol, true, m.leftSort);
    heapSortTable(R, rightCol, true, m.rightSort);
    m.leftCount = L.rows.size();
    m.rightCount = R.rows.size();
    for (size_t i = 0; i < L.cols.size(); ++i) m.output.cols.push_back({leftPrefix + L.cols[i].name, L.cols[i].numeric});
    for (size_t i = 0; i < R.cols.size(); ++i) m.output.cols.push_back({rightPrefix + R.cols[i].name, R.cols[i].numeric});

    bool numeric = L.cols[static_cast<size_t>(leftCol)].numeric;
    size_t i = 0, j = 0;
    bool leftHit = false;
    while (i < L.rows.size() && j < R.rows.size()) {
        int c = compareCells(L.rows[i][static_cast<size_t>(leftCol)], R.rows[j][static_cast<size_t>(rightCol)], numeric);
        ++m.comparisons;
        if (c < 0) {
            if (!leftHit) ++m.leftUnmatched;
            leftHit = false;
            ++i;
        } else if (c > 0) {
            ++m.rightUnmatched;
            ++j;
        } else {
            std::vector<std::string> row = L.rows[i];
            row.insert(row.end(), R.rows[j].begin(), R.rows[j].end());
            m.output.rows.push_back(row);
            ++m.matched;
            leftHit = true;
            ++j;
        }
    }
    while (i < L.rows.size()) {
        if (!leftHit) ++m.leftUnmatched;
        leftHit = false;
        ++i;
    }
    while (j < R.rows.size()) {
        ++m.rightUnmatched;
        ++j;
    }
    return m;
}

// ------------------------------------------------------ buffered reading
bool processRegistrationsBuffered(FixedRecordFile &file, size_t bufferRecords, BufferRun &out, std::string &err)
{
    out = BufferRun();
    if (bufferRecords < 1) bufferRecords = 1;
    out.bufferRecords = bufferRecords;
    if (!file.isOpen()) {
        err = "Registrations file is not open.";
        return false;
    }
    uint32_t rs = file.recordSize();
    int64_t offset = file.firstOffset();
    uint64_t calls0 = file.readCalls;
    auto t0 = std::chrono::steady_clock::now();
    Bytes buf;
    uint32_t got = 0;
    while (file.readBlock(offset, static_cast<uint32_t>(bufferRecords), buf, got)) {
        size_t active = 0;
        for (uint32_t i = 0; i < got; ++i) {                      // process the records held in the buffer
            Bytes rec(buf.begin() + static_cast<std::ptrdiff_t>(i) * rs, buf.begin() + static_cast<std::ptrdiff_t>(i + 1) * rs);
            if (rec[0] != 1) continue;
            Registration r;
            if (!RegistrationTraits::fromBytes(rec, r)) continue;
            ++active;
            ++out.records;
            if (out.batches == 0 && out.firstBatchIds.size() < 64) out.firstBatchIds.push_back(r.id);
            if (r.status == "Confirmed") {
                out.confirmedPaise += r.amountPaise;
                ++out.confirmedCount;
            }
        }
        if (out.batchRecords.size() < 40) out.batchRecords.push_back(active);
        ++out.batches;
        offset += static_cast<int64_t>(got) * rs;
    }
    auto t1 = std::chrono::steady_clock::now();
    out.millis = std::chrono::duration<double, std::milli>(t1 - t0).count();
    out.readCalls = file.readCalls - calls0;
    return true;
}

// -------------------------------------------------- external sort + merge
namespace {
struct RegKey {
    static bool less(const Registration &a, const Registration &b)
    {
        if (a.eventId != b.eventId) return a.eventId < b.eventId;
        return a.id < b.id;
    }
};

std::string keyText(const Registration &r) { return std::to_string(r.eventId) + "/" + std::to_string(r.id); }

struct HeapItem {
    Registration reg;
    size_t run;
};
struct HeapGreater {
    uint64_t *counter;
    bool operator()(const HeapItem &a, const HeapItem &b) const
    {
        ++*counter;
        return RegKey::less(b.reg, a.reg);        // makes std::priority_queue a MIN-heap
    }
};
} // namespace

std::vector<Registration> readRawRegistrations(const std::string &path, size_t maxRecords)
{
    std::vector<Registration> v;
    std::ifstream in(path, std::ios::binary);
    Bytes rec(REGISTRATION_RECORD_SIZE);
    while (v.size() < maxRecords && in.read(reinterpret_cast<char *>(rec.data()), REGISTRATION_RECORD_SIZE)) {
        Registration r;
        if (RegistrationTraits::fromBytes(rec, r)) v.push_back(r);
    }
    return v;
}

bool externalSortRegistrations(FixedRecordFile &regFile, size_t runCount, const std::string &tmpDir,
                               MergeStats &st, std::string &err)
{
    st = MergeStats();
    if (runCount < 2) runCount = 2;
    std::error_code ec;
    std::filesystem::create_directories(tmpDir, ec);

    // pass 1: count active records
    size_t total = 0;
    {
        int64_t pos = regFile.firstOffset(), off = 0;
        Bytes b;
        while (regFile.next(pos, off, b))
            if (b[0] == 1) ++total;
    }
    if (total == 0) {
        err = "There are no registrations to sort. Add or generate some first.";
        return false;
    }
    st.totalRecords = total;
    size_t runSize = (total + runCount - 1) / runCount;

    // pass 2: create sorted runs (only one run is held in memory at a time)
    std::vector<std::string> runPaths;
    {
        int64_t pos = regFile.firstOffset(), off = 0;
        Bytes b;
        std::vector<Registration> chunk;
        auto flushChunk = [&]() -> bool {
            if (chunk.empty()) return true;
            SortStats ss;
            heapSort(chunk, RegKey::less, ss);
            st.sortComparisons += ss.comparisons;
            std::string p = tmpDir + "/run_" + std::to_string(runPaths.size() + 1) + ".dat";
            std::ofstream o(p, std::ios::binary | std::ios::trunc);
            if (!o) {
                err = "Cannot create run file: " + p;
                return false;
            }
            for (size_t i = 0; i < chunk.size(); ++i) {
                Bytes rb = RegistrationTraits::toBytes(chunk[i]);
                o.write(reinterpret_cast<char *>(rb.data()), static_cast<std::streamsize>(rb.size()));
            }
            runPaths.push_back(p);
            st.runSizes.push_back(chunk.size());
            st.runFirstKey.push_back(keyText(chunk.front()));
            st.runLastKey.push_back(keyText(chunk.back()));
            chunk.clear();
            return true;
        };
        while (regFile.next(pos, off, b)) {
            Registration r;
            if (b[0] != 1 || !RegistrationTraits::fromBytes(b, r)) continue;
            chunk.push_back(r);
            if (chunk.size() == runSize && !flushChunk()) return false;
        }
        if (!flushChunk()) return false;
    }
    st.runs = runPaths.size();

    // pass 3: k-way merge with a min-heap holding one record from each run
    std::vector<std::ifstream> ins(runPaths.size());
    std::priority_queue<HeapItem, std::vector<HeapItem>, HeapGreater> heap(HeapGreater{&st.mergeComparisons});
    Bytes rb(REGISTRATION_RECORD_SIZE);
    auto pull = [&](size_t k) {
        if (ins[k].read(reinterpret_cast<char *>(rb.data()), REGISTRATION_RECORD_SIZE)) {
            HeapItem it;
            RegistrationTraits::fromBytes(rb, it.reg);
            it.run = k;
            heap.push(it);
        }
    };
    for (size_t k = 0; k < runPaths.size(); ++k) {
        ins[k].open(runPaths[k], std::ios::binary);
        pull(k);
    }
    st.outputPath = tmpDir + "/registrations_sorted.dat";
    std::ofstream out(st.outputPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        err = "Cannot create merge output file.";
        return false;
    }
    while (!heap.empty()) {
        HeapItem top = heap.top();
        heap.pop();
        Bytes ob = RegistrationTraits::toBytes(top.reg);
        out.write(reinterpret_cast<char *>(ob.data()), static_cast<std::streamsize>(ob.size()));
        ++st.outputRecords;
        pull(top.run);
    }
    out.close();
    for (size_t k = 0; k < ins.size(); ++k) ins[k].close();

    // verification: read the output back, check order and count
    std::vector<Registration> all = readRawRegistrations(st.outputPath, total + 1);
    st.countOk = (all.size() == total);
    st.sortedOk = true;
    for (size_t i = 1; i < all.size(); ++i)
        if (RegKey::less(all[i], all[i - 1])) st.sortedOk = false;
    return true;
}

} // namespace evara
