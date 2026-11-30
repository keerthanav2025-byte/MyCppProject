// Crypto.h - SHA-256, HMAC-SHA-256 and PBKDF2 (used to store the admin password as a salted hash).
// These are the standard algorithms written out in plain C++ so that no extra library is needed.
// Verified against the published PBKDF2-HMAC-SHA256 test vectors (see tests/core_tests.cpp).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace evara {
namespace crypto {

typedef std::vector<uint8_t> ByteVec;

ByteVec sha256(const ByteVec &data);
ByteVec hmacSha256(const ByteVec &key, const ByteVec &message);
ByteVec pbkdf2Sha256(const std::string &password, const ByteVec &salt, uint32_t iterations, size_t keyLength);
std::string toHex(const ByteVec &bytes);
bool constantTimeEqual(const ByteVec &a, const ByteVec &b);
ByteVec randomBytes(size_t n);

} // namespace crypto
} // namespace evara
