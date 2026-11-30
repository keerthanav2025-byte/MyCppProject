// RecordStore.h - one generic store used for events, participants and registrations.
//
// A store ties together: the data file, the primary index, the secondary index.
// Every add / update / delete changes the data file AND both indexes, and then
// saves the index files, so they stay consistent. verifyIndexes() proves it.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "Indexes.h"
#include "RecordFiles.h"
#include "Records.h"

namespace evara {

// Size and modification time of a data file. If another EVARA program changed the file,
// the stamp differs from the one we remembered and our in-memory indexes must be rebuilt.
struct FileStamp {
    int64_t size = -1;
    int64_t mtime = 0;
    bool operator==(const FileStamp &o) const { return size == o.size && mtime == o.mtime; }
    bool operator!=(const FileStamp &o) const { return !(*this == o); }
};

struct OpCounts {
    uint64_t inserts = 0, updates = 0, deletes = 0, reads = 0;
};

template <class Traits, class File>
class RecordStore {
public:
    typedef typename Traits::Rec Rec;

    explicit RecordStore(File &file) : file_(file) {}

    // Opens the data file, then loads the index files. If an index file is missing,
    // damaged or out of date, both indexes are rebuilt from the data file.
    bool open(const std::string &indexPrefix, std::string &message)
    {
        prefix_ = indexPrefix;
        std::string err;
        if (!file_.open(err)) {
            message = err;
            return false;
        }
        bool okP = primary_.load(prefix_ + ".pidx", file_.fileSize());
        bool okS = secondary_.load(prefix_ + ".sidx", file_.fileSize());
        if (okP && okS) {
            message = "indexes loaded from index files";
        } else {
            rebuildIndexes();
            saveIndexes();
            message = "indexes were missing or out of date and were rebuilt from the data file";
        }
        markSynced();
        return true;
    }

    // ---- consistency with other programs using the same files ----
    FileStamp currentStamp() const
    {
        FileStamp st;
        st.size = file_.fileSize();
        std::error_code ec;
        auto t = std::filesystem::last_write_time(file_.path(), ec);
        st.mtime = ec ? 0 : static_cast<int64_t>(t.time_since_epoch().count());
        return st;
    }
    void markSynced() { synced_ = currentStamp(); }
    // Returns true when another program had changed the file and the indexes were rebuilt.
    bool syncIfChanged()
    {
        if (currentStamp() == synced_) return false;
        rebuildIndexes();
        markSynced();
        ++syncCount;
        return true;
    }
    uint64_t syncCount = 0;

    void setAutosave(bool on) { autosave_ = on; }

    bool add(Rec &r, std::string &err)
    {
        err = Traits::validate(r);
        if (!err.empty()) return false;
        int32_t id = Traits::getId(r);
        if (id <= 0) {
            id = static_cast<int32_t>(file_.takeNextId());
            Traits::setId(r, id);
        } else {
            int64_t dummy;
            if (primary_.find(id, dummy)) {
                err = "Duplicate identifier: ID " + std::to_string(id) + " already exists.";
                return false;
            }
            file_.raiseNextId(static_cast<uint32_t>(id) + 1);
        }
        int64_t off = 0;
        if (!file_.append(Traits::toBytes(r), off, err)) return false;
        primary_.insert(id, off);
        secondary_.insert(Traits::secondaryKey(r), id);
        ++ops.inserts;
        if (autosave_) saveIndexes();
        markSynced();
        return true;
    }

    bool get(int32_t id, Rec &out, int *comparisons = nullptr)
    {
        int64_t off;
        if (!primary_.find(id, off, comparisons)) return false;
        return readAt(off, out);
    }

    bool exists(int32_t id) const
    {
        int64_t off;
        return primary_.find(id, off);
    }

    bool update(const Rec &r, std::string &err)
    {
        err = Traits::validate(r);
        if (!err.empty()) return false;
        int32_t id = Traits::getId(r);
        int64_t off;
        if (!primary_.find(id, off)) {
            err = "Record not found: ID " + std::to_string(id) + ".";
            return false;
        }
        Rec old;
        if (!readAt(off, old)) {
            err = "Could not read the existing record.";
            return false;
        }
        int64_t newOff = off;
        if (!file_.write(off, Traits::toBytes(r), newOff, err)) return false;
        if (newOff != off) primary_.update(id, newOff);
        std::string oldKey = Traits::secondaryKey(old), newKey = Traits::secondaryKey(r);
        if (oldKey != newKey) {
            secondary_.remove(oldKey, id);
            secondary_.insert(newKey, id);
        }
        ++ops.updates;
        if (autosave_) saveIndexes();
        markSynced();
        return true;
    }

    bool remove(int32_t id, std::string &err)
    {
        int64_t off;
        if (!primary_.find(id, off)) {
            err = "Record not found: ID " + std::to_string(id) + ".";
            return false;
        }
        Rec old;
        if (!readAt(off, old) || !file_.markDeleted(off)) {
            err = "Could not delete the record.";
            return false;
        }
        primary_.remove(id);
        secondary_.remove(Traits::secondaryKey(old), id);
        ++ops.deletes;
        if (autosave_) saveIndexes();
        markSynced();
        return true;
    }

    // Sequential processing: read the whole file from the first record to the last.
    std::vector<Rec> scanAll()
    {
        std::vector<Rec> v;
        int64_t pos = file_.firstOffset(), off = 0;
        Bytes b;
        while (file_.next(pos, off, b)) {
            Rec r;
            if (b[0] == 1 && Traits::fromBytes(b, r)) v.push_back(r);
        }
        return v;
    }

    // Same as scanAll but also returns the byte offset; counts skipped deleted records.
    std::vector<std::pair<int64_t, Rec>> scanWithOffsets(uint64_t &deletedSkipped)
    {
        std::vector<std::pair<int64_t, Rec>> v;
        deletedSkipped = 0;
        int64_t pos = file_.firstOffset(), off = 0;
        Bytes b;
        while (file_.next(pos, off, b)) {
            Rec r;
            if (b[0] == 1 && Traits::fromBytes(b, r)) v.push_back(std::make_pair(off, r));
            else ++deletedSkipped;
        }
        return v;
    }

    // Records in identifier order, read through the primary index (indexed sequential).
    std::vector<Rec> inKeyOrder()
    {
        std::vector<Rec> v;
        for (size_t i = 0; i < primary_.entries().size(); ++i) {
            Rec r;
            if (readAt(primary_.entries()[i].loc, r)) v.push_back(r);
        }
        return v;
    }

    std::vector<Rec> findByPrefix(const std::string &prefix)
    {
        std::vector<Rec> v;
        std::vector<int32_t> ids = secondary_.findPrefix(toLower(prefix));
        for (size_t i = 0; i < ids.size(); ++i) {
            Rec r;
            if (get(ids[i], r)) v.push_back(r);
        }
        return v;
    }

    size_t count() const { return primary_.size(); }

    // Reads the record stored at a byte offset (used by direct / indexed access).
    bool readRecordAt(int64_t off, Rec &r) { return readAt(off, r); }

    // Total slots in the file and how many of them hold deleted records.
    void slotStats(int64_t &total, int64_t &deleted)
    {
        total = 0;
        deleted = 0;
        int64_t pos = file_.firstOffset(), off = 0;
        Bytes b;
        while (file_.next(pos, off, b)) {
            ++total;
            if (b[0] != 1) ++deleted;
        }
    }

    void rebuildIndexes()
    {
        primary_.clear();
        secondary_.clear();
        int64_t pos = file_.firstOffset(), off = 0;
        Bytes b;
        while (file_.next(pos, off, b)) {
            Rec r;
            if (b[0] != 1 || !Traits::fromBytes(b, r)) continue;
            if (primary_.insert(Traits::getId(r), off)) secondary_.insert(Traits::secondaryKey(r), Traits::getId(r));
        }
    }

    bool saveIndexes()
    {
        bool a = primary_.save(prefix_ + ".pidx", file_.fileSize());
        bool b = secondary_.save(prefix_ + ".sidx", file_.fileSize());
        markSynced();
        return a && b;
    }

    // Compares the indexes with the data file. Returns true when they agree.
    bool verifyIndexes(std::vector<std::string> &report)
    {
        report.clear();
        bool ok = true;
        size_t active = 0, wrongLoc = 0, missingSec = 0;
        int64_t pos = file_.firstOffset(), off = 0;
        Bytes b;
        while (file_.next(pos, off, b)) {
            Rec r;
            if (b[0] != 1 || !Traits::fromBytes(b, r)) continue;
            ++active;
            int64_t loc;
            if (!primary_.find(Traits::getId(r), loc) || loc != off) ++wrongLoc;
            if (!secondary_.contains(Traits::secondaryKey(r), Traits::getId(r))) ++missingSec;
        }
        report.push_back("Active records in data file: " + std::to_string(active));
        report.push_back("Primary index entries: " + std::to_string(primary_.size()));
        report.push_back("Secondary index entries: " + std::to_string(secondary_.size()));
        if (active != primary_.size()) ok = false;
        if (active != secondary_.size()) ok = false;
        if (wrongLoc) ok = false;
        if (missingSec) ok = false;
        // every primary entry must point to an active record with the same id
        size_t bad = 0;
        for (size_t i = 0; i < primary_.entries().size(); ++i) {
            Rec r;
            if (!readAt(primary_.entries()[i].loc, r) || Traits::getId(r) != primary_.entries()[i].key) ++bad;
        }
        if (bad) ok = false;
        report.push_back("Records whose index entry is missing or points to a wrong position: " + std::to_string(wrongLoc));
        report.push_back("Secondary entries missing: " + std::to_string(missingSec));
        report.push_back("Primary entries pointing to a wrong record: " + std::to_string(bad));
        report.push_back(ok ? "RESULT: data file and indexes are CONSISTENT." : "RESULT: INCONSISTENT - use Rebuild.");
        return ok;
    }

    // Physically removes deleted records and rebuilds the indexes.
    bool compact(std::string &err)
    {
        std::string tmp = file_.path() + ".tmp";
        if (!file_.copyActiveTo(tmp, err)) return false;
        std::string path = file_.path();
        file_.close();
        std::error_code ec;
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
        if (ec) {
            err = "Could not replace the data file: " + ec.message();
            return false;
        }
        if (!file_.open(err)) return false;
        rebuildIndexes();
        saveIndexes();
        markSynced();
        return true;
    }

    File &file() { return file_; }
    PrimaryIndex &primary() { return primary_; }
    SecondaryIndex &secondary() { return secondary_; }
    OpCounts ops;

private:
    bool readAt(int64_t off, Rec &r)
    {
        Bytes b;
        if (!file_.read(off, b) || b.empty() || b[0] != 1) return false;
        ++ops.reads;
        return Traits::fromBytes(b, r);
    }

    File &file_;
    std::string prefix_;
    PrimaryIndex primary_;
    SecondaryIndex secondary_;
    bool autosave_ = true;
    FileStamp synced_;
};

typedef RecordStore<EventTraits, FixedRecordFile> EventStore;
typedef RecordStore<EventInfoTraits, VarRecordFile> EventInfoStore;
typedef RecordStore<PaymentTraits, FixedRecordFile> PaymentStore;
typedef RecordStore<ParticipantTraits, VarRecordFile> ParticipantStore;
typedef RecordStore<RegistrationTraits, FixedRecordFile> RegistrationStore;

} // namespace evara
