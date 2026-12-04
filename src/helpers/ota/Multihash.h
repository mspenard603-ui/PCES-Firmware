#pragma once

#include <stdint.h>
#include <stddef.h>
#include "Utils.h"        // mesh::Utils::sha256 (real on device; real host SHA-256 via test/mocks)
#include "OtaFormat.h"

// On nRF52 MeshCore builds with USE_CC310_HW_CRYPTO, and Utils::sha256 then hashes on the CryptoCell.
// The CryptoCell reads its input by DMA from RAM only, and the OTA code hashes data in memory-mapped
// flash (the running image for its EndF trailer, the staged .mota at install). Those hashes come out
// wrong, so the OTA code hashes in software there. (SenseCAP Solar, 2026-12-04: "cannot read running
// firmware (no EndF)" on an image whose EndF was intact, as a read-back of its flash showed.)
#if defined(NRF52_PLATFORM) && defined(USE_CC310_HW_CRYPTO)
  #include <SHA256.h>
  #define MOTA_SOFTWARE_SHA256 1
#endif

// Thin multihash helpers: SHA-256 truncated to N bytes. No state, no allocation.

namespace mesh {
namespace ota {

inline void sha256_trunc(uint8_t* out, size_t out_len, const uint8_t* data, size_t len) {
#if defined(MOTA_SOFTWARE_SHA256)
  SHA256 sha;
  sha.update(data, len);
  sha.finalize(out, out_len);
#else
  mesh::Utils::sha256(out, out_len, data, (int)len);
#endif
}

inline void sha256_trunc2(uint8_t* out, size_t out_len,
                          const uint8_t* a, size_t a_len,
                          const uint8_t* b, size_t b_len) {
#if defined(MOTA_SOFTWARE_SHA256)
  SHA256 sha;
  sha.update(a, a_len);
  sha.update(b, b_len);
  sha.finalize(out, out_len);
#else
  mesh::Utils::sha256(out, out_len, a, (int)a_len, b, (int)b_len);
#endif
}

inline void mh4(uint8_t out[4], const uint8_t* data, size_t len)  { sha256_trunc(out, 4, data, len); }
inline void mh8(uint8_t out[8], const uint8_t* data, size_t len)  { sha256_trunc(out, 8, data, len); }
inline void mh32(uint8_t out[32], const uint8_t* data, size_t len){ sha256_trunc(out, 32, data, len); }

} // namespace ota
} // namespace mesh
