// Algorithms.h - Heap Sort, linear/binary search, file matching, buffered
// processing and external multi-way merge.
//
// Searching and sorting work on a "Table" (rows of text cells) so one implementation
// serves events, participants and registrations.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "RecordFiles.h"
#include "Records.h"

namespace evara {

struct Column {
    std::string name;
    bool numeric;
};

struct Table {
    std::vector<Column> cols;
    std::vector<std::vector<std::string>> rows;
};

// Compares two cells. Numeric columns compare as numbers, text columns without case.
int compareCells(const std::string &a, const std::string &b, bool numeric);

// ------------------------------------------------------------- Heap Sort
struct SortStats {
    uint64_t comparisons = 0;
    uint64_t swaps = 0;
    size_t records = 0;
    bool verified = false;     // result checked to be in order
};

// Generic Heap Sort (max-heap, in place, O(n log n)). 'less' defines the order.
template <class T, class Less>
void heapSort(std::vector<T> &a, Less less, SortStats &st);

// Sorts table rows by one column (ties are broken by the first column = id).
void heapSortTable(Table &t, int col, bool ascending, SortStats &st);
bool isSortedBy(const Table &t, int col, bool ascending);

// ---------------------------------------------------------------- Search
struct SearchStats {
    bool found = false;
    std::vector<size_t> hits;          // row numbers of matches
    uint64_t comparisons = 0;
    std::string method;
    std::string note;
};

// Linear search: examines every row (exact match, text ignoring case).
SearchStats linearSearch(const Table &t, int col, const std::string &key);
// Binary search: requires the table to be sorted ascending by 'col'. Checks the
// precondition first and refuses to run when it is not met.
SearchStats binarySearch(const Table &t, int col, const std::string &key);

// ------------------------------------------------------------ File matching
struct MatchResult {
    Table output;                      // matched pairs (left columns + right columns)
    size_t leftCount = 0, rightCount = 0, matched = 0;
    size_t leftUnmatched = 0, rightUnmatched = 0;
    uint64_t comparisons = 0;
    SortStats leftSort, rightSort;
};
// Co-sequential match: both inputs are heap-sorted on the key column, then scanned
// once from the top. Left keys are expected to be unique (one-to-many match).
MatchResult matchTables(const Table &left, int leftCol, const std::string &leftPrefix,
                        const Table &right, int rightCol, const std::string &rightPrefix);

// ------------------------------------------------------- Buffer processing
struct BufferRun {
    size_t bufferRecords = 0;          // records per read request
    size_t records = 0;                // active records processed
    size_t batches = 0;                // read requests that returned data
    uint64_t readCalls = 0;            // read requests counted by the file object
    double millis = 0.0;               // measured wall-clock time
    int64_t confirmedPaise = 0;        // task: total amount of Confirmed registrations
    size_t confirmedCount = 0;
    std::vector<int32_t> firstBatchIds;            // ids held by the buffer in the first batch
    std::vector<size_t> batchRecords;              // records per batch (first 40 batches)
};
// Reads registrations.dat through a buffer of 'bufferRecords' records.
// bufferRecords = 1 means "no buffering": one read request per record.
bool processRegistrationsBuffered(FixedRecordFile &file, size_t bufferRecords, BufferRun &out, std::string &err);

// -------------------------------------------------- External sort / merging
struct MergeStats {
    size_t totalRecords = 0;
    size_t runs = 0;
    std::vector<size_t> runSizes;
    std::vector<std::string> runFirstKey, runLastKey;     // "eventId/regId" of first and last record of each run
    size_t outputRecords = 0;
    bool sortedOk = false;
    bool countOk = false;
    uint64_t sortComparisons = 0;
    uint64_t mergeComparisons = 0;
    std::string outputPath;
};
// 1) splits the registrations into 'runCount' runs, each heap-sorted by (eventId, id)
//    and written to its own run file, only one run is in memory at a time;
// 2) merges all runs with a k-way merge (min-heap) into one sorted output file.
bool externalSortRegistrations(FixedRecordFile &regFile, size_t runCount, const std::string &tmpDir,
                               MergeStats &st, std::string &err);
// Reads the first 'maxRecords' records of a raw run/merge file (records without header).
std::vector<Registration> readRawRegistrations(const std::string &path, size_t maxRecords);

// ====================================================== template definition
template <class T, class Less>
static void siftDown(std::vector<T> &a, size_t start, size_t end, Less &less, SortStats &st)
{
    size_t root = start;
    while (true) {
        size_t child = 2 * root + 1;
        if (child >= end) break;
        if (child + 1 < end) {
            ++st.comparisons;
            if (less(a[child], a[child + 1])) ++child;
        }
        ++st.comparisons;
        if (less(a[root], a[child])) {
            std::swap(a[root], a[child]);
            ++st.swaps;
            root = child;
        } else {
            break;
        }
    }
}

template <class T, class Less>
void heapSort(std::vector<T> &a, Less less, SortStats &st)
{
    st.records = a.size();
    size_t n = a.size();
    if (n < 2) return;
    for (size_t s = n / 2; s-- > 0;)                 // phase 1: build the max-heap
        siftDown(a, s, n, less, st);
    for (size_t end = n - 1; end > 0; --end) {       // phase 2: move the largest to the end
        std::swap(a[0], a[end]);
        ++st.swaps;
        siftDown(a, 0, end, less, st);
    }
}

} // namespace evara
