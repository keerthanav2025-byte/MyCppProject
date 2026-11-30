#include "Indexes.h"

#include <algorithm>
#include <cstring>
#include <fstream>

namespace evara {

// ------------------------------------------------------------ file helpers
static void wr32(std::ofstream &o, uint32_t v)
{
    unsigned char b[4];
    for (int i = 0; i < 4; ++i) b[i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
    o.write(reinterpret_cast<char *>(b), 4);
}
static void wr64(std::ofstream &o, uint64_t v)
{
    unsigned char b[8];
    for (int i = 0; i < 8; ++i) b[i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
    o.write(reinterpret_cast<char *>(b), 8);
}
static bool rd32(std::ifstream &in, uint32_t &v)
{
    unsigned char b[4];
    if (!in.read(reinterpret_cast<char *>(b), 4)) return false;
    v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(b[i]) << (8 * i);
    return true;
}
static bool rd64(std::ifstream &in, uint64_t &v)
{
    unsigned char b[8];
    if (!in.read(reinterpret_cast<char *>(b), 8)) return false;
    v = 0;
    for (int i = 0; i < 8; ++i) v |= static_cast<uint64_t>(b[i]) << (8 * i);
    return true;
}

// ----------------------------------------------------------- PrimaryIndex
size_t PrimaryIndex::lowerBound(int32_t key, int *comparisons) const
{
    size_t lo = 0, hi = e_.size();
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (comparisons) ++*comparisons;
        if (e_[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

bool PrimaryIndex::insert(int32_t key, int64_t loc)
{
    size_t pos = lowerBound(key);
    if (pos < e_.size() && e_[pos].key == key) return false;
    IndexEntry en = {key, loc};
    e_.insert(e_.begin() + static_cast<std::ptrdiff_t>(pos), en);
    return true;
}

bool PrimaryIndex::find(int32_t key, int64_t &loc, int *comparisons) const
{
    size_t pos = lowerBound(key, comparisons);
    if (pos < e_.size() && e_[pos].key == key) {
        loc = e_[pos].loc;
        return true;
    }
    return false;
}

bool PrimaryIndex::update(int32_t key, int64_t loc)
{
    size_t pos = lowerBound(key);
    if (pos < e_.size() && e_[pos].key == key) {
        e_[pos].loc = loc;
        return true;
    }
    return false;
}

bool PrimaryIndex::remove(int32_t key)
{
    size_t pos = lowerBound(key);
    if (pos < e_.size() && e_[pos].key == key) {
        e_.erase(e_.begin() + static_cast<std::ptrdiff_t>(pos));
        return true;
    }
    return false;
}

// File format: "EVPI" | count u32 | dataFileSize u64 | count x (key i32, loc i64)
bool PrimaryIndex::save(const std::string &path, int64_t dataFileSize) const
{
    std::ofstream o(path, std::ios::binary | std::ios::trunc);
    if (!o) return false;
    o.write("EVPI", 4);
    wr32(o, static_cast<uint32_t>(e_.size()));
    wr64(o, static_cast<uint64_t>(dataFileSize));
    for (size_t i = 0; i < e_.size(); ++i) {
        wr32(o, static_cast<uint32_t>(e_[i].key));
        wr64(o, static_cast<uint64_t>(e_[i].loc));
    }
    o.flush();
    return static_cast<bool>(o);
}

bool PrimaryIndex::load(const std::string &path, int64_t dataFileSize)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[4];
    uint32_t count = 0;
    uint64_t size = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, "EVPI", 4) != 0) return false;
    if (!rd32(in, count) || !rd64(in, size)) return false;
    if (static_cast<int64_t>(size) != dataFileSize) return false;      // stale index
    std::vector<IndexEntry> v;
    v.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t k;
        uint64_t l;
        if (!rd32(in, k) || !rd64(in, l)) return false;
        IndexEntry en = {static_cast<int32_t>(k), static_cast<int64_t>(l)};
        if (!v.empty() && v.back().key >= en.key) return false;        // must be strictly sorted
        v.push_back(en);
    }
    e_.swap(v);
    return true;
}

// --------------------------------------------------------- SecondaryIndex
static bool secLess(const SecondaryEntry &a, const SecondaryEntry &b)
{
    if (a.key != b.key) return a.key < b.key;
    return a.id < b.id;
}

void SecondaryIndex::insert(const std::string &key, int32_t id)
{
    SecondaryEntry en = {key, id};
    auto it = std::lower_bound(e_.begin(), e_.end(), en, secLess);
    e_.insert(it, en);
}

bool SecondaryIndex::remove(const std::string &key, int32_t id)
{
    SecondaryEntry en = {key, id};
    auto it = std::lower_bound(e_.begin(), e_.end(), en, secLess);
    if (it != e_.end() && it->key == key && it->id == id) {
        e_.erase(it);
        return true;
    }
    return false;
}

bool SecondaryIndex::contains(const std::string &key, int32_t id) const
{
    SecondaryEntry en = {key, id};
    auto it = std::lower_bound(e_.begin(), e_.end(), en, secLess);
    return it != e_.end() && it->key == key && it->id == id;
}

std::vector<int32_t> SecondaryIndex::findPrefix(const std::string &prefix) const
{
    std::vector<int32_t> ids;
    SecondaryEntry probe = {prefix, -2147483647 - 1};
    auto it = std::lower_bound(e_.begin(), e_.end(), probe, secLess);
    for (; it != e_.end() && it->key.compare(0, prefix.size(), prefix) == 0; ++it) ids.push_back(it->id);
    return ids;
}

// File format: "EVSI" | count u32 | dataFileSize u64 | count x (len u32, key bytes, id i32)
bool SecondaryIndex::save(const std::string &path, int64_t dataFileSize) const
{
    std::ofstream o(path, std::ios::binary | std::ios::trunc);
    if (!o) return false;
    o.write("EVSI", 4);
    wr32(o, static_cast<uint32_t>(e_.size()));
    wr64(o, static_cast<uint64_t>(dataFileSize));
    for (size_t i = 0; i < e_.size(); ++i) {
        wr32(o, static_cast<uint32_t>(e_[i].key.size()));
        o.write(e_[i].key.data(), static_cast<std::streamsize>(e_[i].key.size()));
        wr32(o, static_cast<uint32_t>(e_[i].id));
    }
    o.flush();
    return static_cast<bool>(o);
}

bool SecondaryIndex::load(const std::string &path, int64_t dataFileSize)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[4];
    uint32_t count = 0;
    uint64_t size = 0;
    if (!in.read(magic, 4) || std::memcmp(magic, "EVSI", 4) != 0) return false;
    if (!rd32(in, count) || !rd64(in, size)) return false;
    if (static_cast<int64_t>(size) != dataFileSize) return false;      // stale index
    std::vector<SecondaryEntry> v;
    v.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t len, id;
        if (!rd32(in, len) || len > 1000) return false;
        std::string key(len, '\0');
        if (len > 0 && !in.read(&key[0], len)) return false;
        if (!rd32(in, id)) return false;
        SecondaryEntry en = {key, static_cast<int32_t>(id)};
        if (!v.empty() && !secLess(v.back(), en)) return false;
        v.push_back(en);
    }
    e_.swap(v);
    return true;
}

// ---------------------------------------------------------- MultiLevelIndex
void MultiLevelIndex::build(const std::vector<IndexEntry> &base, size_t blockSize)
{
    blockSize_ = blockSize < 2 ? 2 : blockSize;
    levels_.clear();
    levels_.push_back(base);
    while (levels_.back().size() > blockSize_) {
        const std::vector<IndexEntry> &low = levels_.back();
        std::vector<IndexEntry> up;
        for (size_t b = 0; b * blockSize_ < low.size(); ++b) {
            IndexEntry en = {low[b * blockSize_].key, static_cast<int64_t>(b)};   // first key of block b
            up.push_back(en);
        }
        levels_.push_back(up);
    }
}

bool MultiLevelIndex::lookup(int32_t key, int64_t &loc, size_t &scanned, std::vector<std::string> &trace) const
{
    scanned = 0;
    trace.clear();
    if (levels_.empty() || levels_[0].empty()) return false;

    size_t from = 0, to = levels_.back().size();                 // range inside the current level
    for (int lvl = static_cast<int>(levels_.size()) - 1; lvl >= 0; --lvl) {
        const std::vector<IndexEntry> &cur = levels_[static_cast<size_t>(lvl)];
        size_t before = scanned;
        if (lvl == 0) {                                          // data level: exact match needed
            for (size_t i = from; i < to; ++i) {
                ++scanned;
                if (cur[i].key == key) {
                    loc = cur[i].loc;
                    trace.push_back("Level 0 (primary index): scanned " + std::to_string(scanned - before) +
                                    " entries, found key " + std::to_string(key));
                    return true;
                }
            }
            trace.push_back("Level 0 (primary index): scanned " + std::to_string(scanned - before) +
                            " entries, key not present");
            return false;
        }
        long chosen = -1;                                        // last entry with entry.key <= key
        for (size_t i = from; i < to; ++i) {
            ++scanned;
            if (cur[i].key <= key) chosen = static_cast<long>(i);
            else break;
        }
        if (chosen < 0) {
            trace.push_back("Level " + std::to_string(lvl) + ": key is smaller than every entry");
            return false;
        }
        size_t block = static_cast<size_t>(cur[static_cast<size_t>(chosen)].loc);
        trace.push_back("Level " + std::to_string(lvl) + ": scanned " + std::to_string(scanned - before) +
                        " entries, follow block " + std::to_string(block) + " of level " + std::to_string(lvl - 1));
        const std::vector<IndexEntry> &lower = levels_[static_cast<size_t>(lvl - 1)];
        from = block * blockSize_;
        to = std::min(lower.size(), from + blockSize_);
    }
    return false;
}

} // namespace evara
