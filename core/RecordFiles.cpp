#include "RecordFiles.h"

#include <cstring>
#include <filesystem>

namespace evara {

static void le32(unsigned char *p, uint32_t v)
{
    for (int i = 0; i < 4; ++i) p[i] = static_cast<unsigned char>((v >> (8 * i)) & 0xFF);
}
static uint32_t rd32(const unsigned char *p)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= static_cast<uint32_t>(p[i]) << (8 * i);
    return v;
}

// ------------------------------------------------------------ base class
RecordFileBase::RecordFileBase(const std::string &path, const char magic[4], uint32_t headerRecordSize)
    : path_(path), headerRecordSize_(headerRecordSize)
{
    std::memcpy(magic_, magic, 4);
}

RecordFileBase::~RecordFileBase() { close(); }

void RecordFileBase::close()
{
    if (f_.is_open()) {
        f_.flush();
        f_.close();
    }
    f_.clear();
}

bool RecordFileBase::readAt(int64_t offset, char *buf, size_t n)
{
    f_.clear();
    f_.seekg(offset, std::ios::beg);
    f_.read(buf, static_cast<std::streamsize>(n));
    return static_cast<size_t>(f_.gcount()) == n;
}

bool RecordFileBase::writeAt(int64_t offset, const char *buf, size_t n)
{
    f_.clear();
    f_.seekp(offset, std::ios::beg);
    f_.write(buf, static_cast<std::streamsize>(n));
    f_.flush();
    return static_cast<bool>(f_);
}

bool RecordFileBase::create(std::string &err)
{
    close();
    {
        std::ofstream o(path_, std::ios::binary | std::ios::trunc);
        if (!o) {
            err = "Cannot create file: " + path_;
            return false;
        }
        unsigned char h[16] = {0};
        std::memcpy(h, magic_, 4);
        le32(h + 4, headerRecordSize_);
        le32(h + 8, 1);                       // first identifier handed out will be 1
        o.write(reinterpret_cast<char *>(h), 16);
        if (!o) {
            err = "Cannot write header: " + path_;
            return false;
        }
    }
    f_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
    if (!f_) {
        err = "Cannot open file: " + path_;
        return false;
    }
    return true;
}

bool RecordFileBase::open(std::string &err)
{
    if (f_.is_open()) return true;
    std::error_code ec;
    if (!std::filesystem::exists(path_, ec)) return create(err);

    f_.open(path_, std::ios::in | std::ios::out | std::ios::binary);
    if (!f_) {
        err = "Cannot open file (is it locked or read-only?): " + path_;
        return false;
    }
    unsigned char h[16];
    if (!readAt(0, reinterpret_cast<char *>(h), 16)) {
        err = "File is too short to be an EVARA data file: " + path_;
        close();
        return false;
    }
    if (std::memcmp(h, magic_, 4) != 0) {
        err = "Wrong file type (bad header): " + path_;
        close();
        return false;
    }
    if (rd32(h + 4) != headerRecordSize_) {
        err = "Record size in the file header does not match this program: " + path_;
        close();
        return false;
    }
    if (!checkBody(err)) {
        close();
        return false;
    }
    return true;
}

int64_t RecordFileBase::fileSize() const
{
    std::error_code ec;
    auto s = std::filesystem::file_size(path_, ec);
    return ec ? 0 : static_cast<int64_t>(s);
}

uint32_t RecordFileBase::peekNextId()
{
    unsigned char h[4] = {0};
    readAt(8, reinterpret_cast<char *>(h), 4);
    return rd32(h);
}

void RecordFileBase::setNextId(uint32_t v)
{
    unsigned char h[4];
    le32(h, v);
    writeAt(8, reinterpret_cast<char *>(h), 4);
}

uint32_t RecordFileBase::takeNextId()
{
    uint32_t v = peekNextId();
    if (v == 0) v = 1;
    setNextId(v + 1);
    return v;
}

void RecordFileBase::raiseNextId(uint32_t v)
{
    if (peekNextId() < v) setNextId(v);
}

// ----------------------------------------------------------- fixed length
FixedRecordFile::FixedRecordFile(const std::string &path, const char magic[4], uint32_t recordSize)
    : RecordFileBase(path, magic, recordSize), recSize_(recordSize)
{
}

int64_t FixedRecordFile::slotCount() const
{
    int64_t s = fileSize();
    return s < FILE_HEADER_SIZE ? 0 : (s - FILE_HEADER_SIZE) / recSize_;
}

bool FixedRecordFile::checkBody(std::string &err)
{
    int64_t body = fileSize() - FILE_HEADER_SIZE;
    if (body < 0 || body % recSize_ != 0) {
        err = "File size is not a whole number of records (file is damaged): " + path_;
        return false;
    }
    return true;
}

bool FixedRecordFile::append(const Bytes &rec, int64_t &offset, std::string &err)
{
    if (rec.size() != recSize_) {
        err = "Internal error: record has the wrong size.";
        return false;
    }
    offset = fileSize();
    if (!writeAt(offset, reinterpret_cast<const char *>(rec.data()), rec.size())) {
        err = "Write failed (disk full or file locked?): " + path_;
        return false;
    }
    ++writeCalls;
    return true;
}

bool FixedRecordFile::read(int64_t offset, Bytes &rec)
{
    if (offset < FILE_HEADER_SIZE || offset + recSize_ > fileSize()) return false;
    rec.assign(recSize_, 0);
    ++readCalls;
    return readAt(offset, reinterpret_cast<char *>(rec.data()), recSize_);
}

bool FixedRecordFile::write(int64_t offset, const Bytes &rec, int64_t &newOffset, std::string &err)
{
    if (rec.size() != recSize_ || offset < FILE_HEADER_SIZE || offset + recSize_ > fileSize()) {
        err = "Cannot update: invalid record position.";
        return false;
    }
    newOffset = offset;                      // fixed length records are updated in place
    if (!writeAt(offset, reinterpret_cast<const char *>(rec.data()), rec.size())) {
        err = "Write failed: " + path_;
        return false;
    }
    ++writeCalls;
    return true;
}

bool FixedRecordFile::next(int64_t &pos, int64_t &offset, Bytes &rec)
{
    if (pos < FILE_HEADER_SIZE) pos = FILE_HEADER_SIZE;
    if (pos + recSize_ > fileSize()) return false;
    offset = pos;
    if (!read(pos, rec)) return false;
    pos += recSize_;
    return true;
}

bool FixedRecordFile::readBlock(int64_t offset, uint32_t count, Bytes &out, uint32_t &got)
{
    got = 0;
    int64_t size = fileSize();
    if (offset < FILE_HEADER_SIZE || offset >= size || count == 0) return false;
    int64_t avail = (size - offset) / recSize_;
    uint32_t n = static_cast<uint32_t>(avail < static_cast<int64_t>(count) ? avail : count);
    out.assign(static_cast<size_t>(n) * recSize_, 0);
    ++readCalls;                               // ONE request for n records
    if (!readAt(offset, reinterpret_cast<char *>(out.data()), out.size())) return false;
    got = n;
    return true;
}

bool FixedRecordFile::markDeleted(int64_t offset)
{
    if (offset < FILE_HEADER_SIZE || offset + recSize_ > fileSize()) return false;
    char zero = 0;
    ++writeCalls;
    return writeAt(offset, &zero, 1);
}

bool FixedRecordFile::copyActiveTo(const std::string &tmpPath, std::string &err)
{
    FixedRecordFile tmp(tmpPath, magic_, recSize_);
    if (!tmp.create(err)) return false;
    int64_t pos = firstOffset(), off = 0;
    Bytes rec;
    while (next(pos, off, rec)) {
        if (rec[0] != 1) continue;
        int64_t newOff = 0;
        if (!tmp.append(rec, newOff, err)) return false;
    }
    tmp.setNextId(peekNextId());
    tmp.close();
    return true;
}

// ------------------------------------------------------- variable length
VarRecordFile::VarRecordFile(const std::string &path, const char magic[4])
    : RecordFileBase(path, magic, 0)
{
}

bool VarRecordFile::checkBody(std::string &err)
{
    // Walk the length prefixes: the last record must end exactly at the end of the file.
    int64_t pos = FILE_HEADER_SIZE, size = fileSize();
    while (pos < size) {
        unsigned char l[4];
        if (pos + 4 > size || !readAt(pos, reinterpret_cast<char *>(l), 4)) break;
        uint32_t len = rd32(l);
        if (len == 0 || len > 100000 || pos + 4 + len > size) {
            err = "Variable-length file is damaged near byte " + std::to_string(pos) + ": " + path_;
            return false;
        }
        pos += 4 + len;
    }
    if (pos != size) {
        err = "Variable-length file ends in the middle of a record: " + path_;
        return false;
    }
    return true;
}

bool VarRecordFile::append(const Bytes &payload, int64_t &offset, std::string &err)
{
    if (payload.empty() || payload.size() > 100000) {
        err = "Internal error: invalid record length.";
        return false;
    }
    Bytes buf(4);
    le32(buf.data(), static_cast<uint32_t>(payload.size()));
    buf.insert(buf.end(), payload.begin(), payload.end());
    offset = fileSize();
    if (!writeAt(offset, reinterpret_cast<const char *>(buf.data()), buf.size())) {
        err = "Write failed (disk full or file locked?): " + path_;
        return false;
    }
    ++writeCalls;
    return true;
}

bool VarRecordFile::read(int64_t offset, Bytes &payload)
{
    int64_t size = fileSize();
    if (offset < FILE_HEADER_SIZE || offset + 4 > size) return false;
    unsigned char l[4];
    ++readCalls;
    if (!readAt(offset, reinterpret_cast<char *>(l), 4)) return false;
    uint32_t len = rd32(l);
    if (len == 0 || len > 100000 || offset + 4 + len > size) return false;
    payload.assign(len, 0);
    ++readCalls;
    return readAt(offset + 4, reinterpret_cast<char *>(payload.data()), len);
}

bool VarRecordFile::write(int64_t offset, const Bytes &payload, int64_t &newOffset, std::string &err)
{
    unsigned char l[4];
    if (!readAt(offset, reinterpret_cast<char *>(l), 4)) {
        err = "Cannot update: invalid record position.";
        return false;
    }
    if (rd32(l) == payload.size()) {           // same length: overwrite in place
        newOffset = offset;
        if (!writeAt(offset + 4, reinterpret_cast<const char *>(payload.data()), payload.size())) {
            err = "Write failed: " + path_;
            return false;
        }
        ++writeCalls;
        return true;
    }
    if (!markDeleted(offset)) {                // different length: delete old, append new
        err = "Write failed: " + path_;
        return false;
    }
    return append(payload, newOffset, err);
}

bool VarRecordFile::next(int64_t &pos, int64_t &offset, Bytes &payload)
{
    if (pos < FILE_HEADER_SIZE) pos = FILE_HEADER_SIZE;
    if (pos + 4 > fileSize()) return false;
    offset = pos;
    if (!read(pos, payload)) return false;
    pos += 4 + static_cast<int64_t>(payload.size());
    return true;
}

bool VarRecordFile::markDeleted(int64_t offset)
{
    char zero = 0;
    ++writeCalls;
    return writeAt(offset + 4, &zero, 1);      // status byte is the first payload byte
}

bool VarRecordFile::copyActiveTo(const std::string &tmpPath, std::string &err)
{
    VarRecordFile tmp(tmpPath, magic_);
    if (!tmp.create(err)) return false;
    int64_t pos = firstOffset(), off = 0;
    Bytes rec;
    while (next(pos, off, rec)) {
        if (rec[0] != 1) continue;
        int64_t newOff = 0;
        if (!tmp.append(rec, newOff, err)) return false;
    }
    tmp.setNextId(peekNextId());
    tmp.close();
    return true;
}

} // namespace evara
