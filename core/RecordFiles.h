// RecordFiles.h - low level binary record files built on std::fstream.
//
// Both file types start with a 16-byte header:
//   0..3   magic text (identifies the file type)
//   4..7   record size (fixed files) or 0 (variable files)
//   8..11  next free identifier (auto-increment counter, kept in the file)
//   12..15 reserved
// Records follow the header. "Offset" everywhere means a byte position in the file.
#pragma once

#include <cstdint>
#include <fstream>
#include <string>

#include "Records.h"

namespace evara {

const int64_t FILE_HEADER_SIZE = 16;

class RecordFileBase {
public:
    RecordFileBase(const std::string &path, const char magic[4], uint32_t headerRecordSize);
    virtual ~RecordFileBase();

    bool open(std::string &err);          // creates the file (with header) if it does not exist
    bool create(std::string &err);        // creates a new EMPTY file (truncates!)
    void close();
    bool isOpen() const { return f_.is_open(); }

    uint32_t peekNextId();                // next id that will be handed out
    uint32_t takeNextId();                // hands out an id and stores the increment
    void raiseNextId(uint32_t v);         // makes sure the counter is at least v
    void setNextId(uint32_t v);

    int64_t fileSize() const;
    const std::string &path() const { return path_; }
    int64_t firstOffset() const { return FILE_HEADER_SIZE; }

    virtual bool markDeleted(int64_t offset) = 0;
    // Copies every active record to a new file (used by compaction).
    virtual bool copyActiveTo(const std::string &tmpPath, std::string &err) = 0;

    uint64_t readCalls = 0;               // number of read requests sent to the file
    uint64_t writeCalls = 0;              // number of write requests sent to the file

protected:
    virtual bool checkBody(std::string &err) { (void)err; return true; }
    bool readAt(int64_t offset, char *buf, size_t n);
    bool writeAt(int64_t offset, const char *buf, size_t n);

    std::string path_;
    char magic_[4];
    uint32_t headerRecordSize_;
    std::fstream f_;
};

// ----------------------------------------------------------- fixed length
class FixedRecordFile : public RecordFileBase {
public:
    FixedRecordFile(const std::string &path, const char magic[4], uint32_t recordSize);

    uint32_t recordSize() const { return recSize_; }
    int64_t slotCount() const;                              // records incl. deleted ones
    int64_t offsetOfRrn(int64_t rrn) const { return FILE_HEADER_SIZE + rrn * recSize_; }
    int64_t rrnOfOffset(int64_t off) const { return (off - FILE_HEADER_SIZE) / recSize_; }

    bool append(const Bytes &rec, int64_t &offset, std::string &err);
    bool read(int64_t offset, Bytes &rec);
    bool write(int64_t offset, const Bytes &rec, int64_t &newOffset, std::string &err);
    bool next(int64_t &pos, int64_t &offset, Bytes &rec);   // sequential: one record per call
    // Buffered read: ONE read request returns up to 'count' consecutive records.
    bool readBlock(int64_t offset, uint32_t count, Bytes &out, uint32_t &got);

    bool markDeleted(int64_t offset) override;
    bool copyActiveTo(const std::string &tmpPath, std::string &err) override;

protected:
    bool checkBody(std::string &err) override;

private:
    uint32_t recSize_;
};

// -------------------------------------------------------- variable length
// On disk each record is:  u32 payloadLength | payload (first payload byte = status)
class VarRecordFile : public RecordFileBase {
public:
    VarRecordFile(const std::string &path, const char magic[4]);

    bool append(const Bytes &payload, int64_t &offset, std::string &err);
    bool read(int64_t offset, Bytes &payload);
    // Same length: overwritten in place. Different length: old record is marked
    // deleted and the new one is appended, so newOffset differs from offset.
    bool write(int64_t offset, const Bytes &payload, int64_t &newOffset, std::string &err);
    bool next(int64_t &pos, int64_t &offset, Bytes &payload);

    bool markDeleted(int64_t offset) override;
    bool copyActiveTo(const std::string &tmpPath, std::string &err) override;

protected:
    bool checkBody(std::string &err) override;
};

} // namespace evara
