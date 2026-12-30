// Streaming SHA-1 for comparing a dump with the known GJXP51 release.
#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#elif defined(__APPLE__)
#include <CommonCrypto/CommonDigest.h>
#elif defined(__ANDROID__)
#include "sha1_portable.hpp"
#else
#include <openssl/evp.h>
#endif

namespace vexxed::installer {

class Sha1 {
public:
  Sha1() {
#if defined(_WIN32)
    Check(BCryptOpenAlgorithmProvider(&m_algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) >= 0);
    if (BCryptCreateHash(m_algorithm, &m_hash, nullptr, 0, nullptr, 0, 0) < 0) {
      BCryptCloseAlgorithmProvider(m_algorithm, 0);
      Check(false);
    }
#elif defined(__APPLE__)
    Check(CC_SHA1_Init(&m_hash));
#elif !defined(__ANDROID__)
    Check(m_hash != nullptr);
    if (EVP_DigestInit_ex(m_hash, EVP_sha1(), nullptr) != 1) {
      EVP_MD_CTX_free(m_hash);
      Check(false);
    }
#endif
  }
  Sha1(const Sha1&) = delete;
  Sha1& operator=(const Sha1&) = delete;
  ~Sha1() {
#if defined(_WIN32)
    BCryptDestroyHash(m_hash);
    BCryptCloseAlgorithmProvider(m_algorithm, 0);
#elif !defined(__APPLE__) && !defined(__ANDROID__)
    EVP_MD_CTX_free(m_hash);
#endif
  }

  void Add(std::uint8_t* data, std::uint32_t size) {
#if defined(_WIN32)
    Check(BCryptHashData(m_hash, data, size, 0) >= 0);
#elif defined(__APPLE__)
    Check(CC_SHA1_Update(&m_hash, data, size));
#elif defined(__ANDROID__)
    m_hash.Add(data, size);
#else
    Check(EVP_DigestUpdate(m_hash, data, size) == 1);
#endif
  }

  std::string Finish() {
#if defined(__ANDROID__)
    const auto digest = m_hash.Finish();
#else
    unsigned char digest[20];
#endif
#if defined(_WIN32)
    Check(BCryptFinishHash(m_hash, digest, sizeof(digest), 0) >= 0);
#elif defined(__APPLE__)
    Check(CC_SHA1_Final(digest, &m_hash));
#elif !defined(__ANDROID__)
    Check(EVP_DigestFinal_ex(m_hash, digest, nullptr) == 1);
#endif
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    for (auto byte : digest) {
      result += hex[byte >> 4];
      result += hex[byte & 15];
    }
    return result;
  }

private:
  static void Check(bool ok) {
    if (!ok)
      throw std::runtime_error("Could not compute a SHA-1 checksum.");
  }
#if defined(_WIN32)
  BCRYPT_ALG_HANDLE m_algorithm{};
  BCRYPT_HASH_HANDLE m_hash{};
#elif defined(__APPLE__)
  CC_SHA1_CTX m_hash{};
#elif defined(__ANDROID__)
  PortableSha1 m_hash;
#else
  EVP_MD_CTX* m_hash = EVP_MD_CTX_new();
#endif
};

} // namespace vexxed::installer
