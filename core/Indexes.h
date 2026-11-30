// Indexes.h - primary index, secondary index and multilevel index.
//
// PrimaryIndex   : sorted array of (key, file offset). Binary search finds a record.
// SecondaryIndex : sorted array of (text key, record id). Many ids can share one key.
// MultiLevelIndex: sparse upper levels built over the primary index (like ISAM).
//
// Primary and secondary indexes are saved in their own files (.pidx / .sidx).
// Each index file remembers the size of the data file it was built for. When the
// program starts and the sizes differ, the index is considered STALE and is rebuilt
// from the data file, so data file and index can not silently disagree.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace evara {

struct IndexEntry {
    int32_t key;
    int64_t loc;      // byte offset in the data file (or a block number in upper index levels)
};

class PrimaryIndex {
public:
    void clear() { e_.clear(); }
    bool insert(int32_t key, int64_t loc);                       // false when the key already exists
    bool find(int32_t key, int64_t &loc, int *comparisons = nullptr) const;
    bool update(int32_t key, int64_t loc);
    bool remove(int32_t key);
    size_t lowerBound(int32_t key, int *comparisons = nullptr) const;   // first position with entry.key >= key
    size_t size() const { return e_.size(); }
    const std::vector<IndexEntry> &entries() const { return e_; }

    bool save(const std::string &path, int64_t dataFileSize) const;
    bool load(const std::string &path, int64_t dataFileSize);    // false if missing, damaged or stale

private:
    std::vector<IndexEntry> e_;
};

struct SecondaryEntry {
    std::string key;
    int32_t id;
};

class SecondaryIndex {
public:
    void clear() { e_.clear(); }
    void insert(const std::string &key, int32_t id);
    bool remove(const std::string &key, int32_t id);
    bool contains(const std::string &key, int32_t id) const;
    std::vector<int32_t> findPrefix(const std::string &prefix) const;   // keys starting with prefix
    size_t size() const { return e_.size(); }
    const std::vector<SecondaryEntry> &entries() const { return e_; }

    bool save(const std::string &path, int64_t dataFileSize) const;
    bool load(const std::string &path, int64_t dataFileSize);

private:
    std::vector<SecondaryEntry> e_;
};

class MultiLevelIndex {
public:
    // Level 0 is the primary index itself. Every higher level holds the first key of
    // each block of the level below, until one level fits in a single block.
    void build(const std::vector<IndexEntry> &base, size_t blockSize);
    bool lookup(int32_t key, int64_t &loc, size_t &entriesScanned, std::vector<std::string> &trace) const;
    size_t levelCount() const { return levels_.size(); }
    size_t blockSize() const { return blockSize_; }
    const std::vector<std::vector<IndexEntry>> &levels() const { return levels_; }

private:
    std::vector<std::vector<IndexEntry>> levels_;
    size_t blockSize_ = 4;
};

} // namespace evara
