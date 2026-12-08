#pragma once

// Codec 3 (CODEC_DETOOLS_SEQUENTIAL_LZMA, ESP32): the .mota payload is a detools sequential patch
// (compression "none") compressed as one LZMA stream:
//
//   [patch size, u32 little-endian][LZMA "alone" header: 5 property bytes, 8 size bytes][LZMA data]
//
// The patch size is the length of the decompressed patch, which detools needs to know up front. The
// alone header's own size field is not used (the encoder writes "unknown" and an end marker).
// LzmaPatchReader decompresses it as detools asks for bytes, reading the compressed data through a
// callback (the staged container in flash), so the patch is never held whole in RAM. It needs RAM
// for the decoder's probability tables and its dictionary: about 16 KB + the dictionary size, which
// the property bytes give and which is capped here so a .mota can't ask for more than a node has.
//
// Header-only and free of platform code so the same reader runs in the host tests.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

extern "C" {
  #include "lzma/LzmaDec.h"   // LZMA SDK decoder (Igor Pavlov, public domain), lzma/README.meshcore.txt
}

namespace mesh {
namespace ota {

static const uint32_t LZMA_SIZE_PREFIX = 4;          // the decompressed patch size, u32 LE
static const uint32_t LZMA_ALONE_HEADER = 13;        // 5 property bytes, 8 (unused) size bytes
static const uint32_t LZMA_DICT_MAX = 64 * 1024;     // the largest dictionary a .mota may ask for
static const unsigned LZMA_LITERAL_BITS_MAX = 3;     // lc + lp: the tables grow 2x per bit
static const uint32_t LZMA_INPUT_CHUNK = 256;        // compressed bytes read from the source at a time

// Reads `len` compressed bytes at `offset` of the payload. False when the read fails.
typedef bool (*LzmaSourceRead)(void* arg, uint32_t offset, uint8_t* buf, uint32_t len);

class LzmaPatchReader {
public:
  LzmaPatchReader() {
    LzmaDec_CONSTRUCT(&_dec);
    _allocated = false;
  }

  ~LzmaPatchReader() {
    end();
  }

  // Reads the size prefix and the properties, and allocates the decoder. False, with the reason in
  // msg (at least 64 bytes), when the payload is too short, asks for too much memory, or the
  // allocation fails.
  bool begin(LzmaSourceRead read, void* arg, uint32_t payload_len, char* msg) {
    end();
    _read = read;
    _arg = arg;
    _payload_len = payload_len;
    if (payload_len < LZMA_SIZE_PREFIX + LZMA_ALONE_HEADER) {
      strcpy(msg, "lzma: payload too short");
      return false;
    }
    uint8_t head[LZMA_SIZE_PREFIX + LZMA_ALONE_HEADER];
    if (!_read(_arg, 0, head, sizeof(head))) {
      strcpy(msg, "lzma: read failed");
      return false;
    }
    _patch_size = (uint32_t)head[0] | ((uint32_t)head[1] << 8) | ((uint32_t)head[2] << 16) | ((uint32_t)head[3] << 24);
    const uint8_t* props = &head[LZMA_SIZE_PREFIX];
    unsigned d = props[0];
    unsigned lc = d % 9;
    d /= 9;
    unsigned lp = d % 5;
    uint32_t dict_size = (uint32_t)props[1] | ((uint32_t)props[2] << 8) | ((uint32_t)props[3] << 16) | ((uint32_t)props[4] << 24);
    if (props[0] >= 9 * 5 * 5) {
      strcpy(msg, "lzma: bad properties");
      return false;
    }
    if (lc + lp > LZMA_LITERAL_BITS_MAX) {
      sprintf(msg, "lzma: lc+lp %u over %u", lc + lp, LZMA_LITERAL_BITS_MAX);
      return false;
    }
    if (dict_size > LZMA_DICT_MAX) {
      sprintf(msg, "lzma: dictionary %lu over %lu", (unsigned long)dict_size, (unsigned long)LZMA_DICT_MAX);
      return false;
    }
    _alloc.Alloc = lzmaAlloc;
    _alloc.Free = lzmaFree;
    if (LzmaDec_Allocate(&_dec, props, LZMA_PROPS_SIZE, &_alloc) != SZ_OK) {
      strcpy(msg, "lzma: out of memory");
      return false;
    }
    _allocated = true;
    LzmaDec_Init(&_dec);
    _src_pos = LZMA_SIZE_PREFIX + LZMA_ALONE_HEADER;
    _in_pos = 0;
    _in_len = 0;
    _dic_read = 0;
    _produced = 0;
    _finished = false;
    return true;
  }

  // The decompressed patch's length, as the payload's prefix gives it.
  uint32_t patchSize() const {
    return _patch_size;
  }

  // The next `n` decompressed bytes. False when the data is corrupt, ends early, or a read fails.
  bool read(uint8_t* buf, uint32_t n) {
    if (!_allocated) {
      return false;
    }
    while (n > 0) {
      // Hand out what the decoder has already put in its dictionary.
      if (_dic_read < _dec.dicPos) {
        uint32_t ready = (uint32_t)(_dec.dicPos - _dic_read);
        uint32_t k = n;
        if (k > ready) {
          k = ready;
        }
        memcpy(buf, &_dec.dic[_dic_read], k);
        _dic_read += k;
        buf += k;
        n -= k;
        _produced += k;
        continue;
      }
      if (_finished) {
        return false;   // asked for more than the stream holds
      }
      // The dictionary is a ring: once all of it has been handed out, decoding starts over at 0.
      if (_dec.dicPos == _dec.dicBufSize) {
        _dec.dicPos = 0;
        _dic_read = 0;
      }
      // At the end of the source the decoder is still called with no input: a match cut off at
      // the end of the dictionary ring is finished from its own state.
      if (_in_pos == _in_len && _src_pos < _payload_len && !refill()) {
        return false;
      }
      SizeT in_size = _in_len - _in_pos;
      ELzmaStatus status;
      SizeT before = _dec.dicPos;
      SRes res = LzmaDec_DecodeToDic(&_dec, _dec.dicBufSize, &_in[_in_pos], &in_size, LZMA_FINISH_ANY, &status);
      _in_pos += (uint32_t)in_size;
      if (res != SZ_OK) {
        return false;
      }
      if (status == LZMA_STATUS_FINISHED_WITH_MARK) {
        _finished = true;
      }
      bool progressed = in_size > 0 || _dec.dicPos != before;
      if (!progressed && !_finished) {
        return false;   // no input used and nothing decoded: the stream is cut short
      }
    }
    return true;
  }

  // Bytes handed out so far.
  uint32_t produced() const {
    return _produced;
  }

  void end() {
    if (_allocated) {
      LzmaDec_Free(&_dec, &_alloc);
      _allocated = false;
    }
  }

private:
  static void* lzmaAlloc(ISzAllocPtr, size_t size) {
    return malloc(size);
  }

  static void lzmaFree(ISzAllocPtr, void* address) {
    free(address);
  }

  // The next chunk of compressed data from the source. False at its end or when a read fails.
  bool refill() {
    if (_src_pos >= _payload_len) {
      return false;
    }
    uint32_t k = _payload_len - _src_pos;
    if (k > LZMA_INPUT_CHUNK) {
      k = LZMA_INPUT_CHUNK;
    }
    if (!_read(_arg, _src_pos, _in, k)) {
      return false;
    }
    _src_pos += k;
    _in_pos = 0;
    _in_len = k;
    return true;
  }

  CLzmaDec _dec;
  ISzAlloc _alloc;
  bool _allocated;
  LzmaSourceRead _read = NULL;
  void* _arg = NULL;
  uint32_t _payload_len = 0;
  uint32_t _patch_size = 0;
  uint32_t _src_pos = 0;
  uint8_t _in[LZMA_INPUT_CHUNK];
  uint32_t _in_pos = 0;
  uint32_t _in_len = 0;
  SizeT _dic_read = 0;
  uint32_t _produced = 0;
  bool _finished = false;
};

}  // namespace ota
}  // namespace mesh
