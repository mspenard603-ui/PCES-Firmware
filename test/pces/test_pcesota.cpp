// Host test for src/helpers/ota/PcesOta (firmware updates over the mesh, receiving side; docs/pces/ota_protocol_spec.md).
//   g++ -std=c++17 -I src -I src/helpers -I test/mocks -o /tmp/to test/pces/test_pcesota.cpp src/helpers/ota/PcesOta.cpp src/helpers/ota/MerkleTree.cpp src/helpers/ota/MotaContainer.cpp src/Utils.cpp && /tmp/to
// A .mota is built here the way tools/mota packs one, pushed through the request handler as the
// station would send it, and the staged container must come out byte for byte the same.
#include "ota/PcesOta.h"
#include "ota/MotaContainer.h"
#include "ota/MerkleTree.h"
#include "ota/Multihash.h"
#include "ota/OtaByteIO.h"
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace mesh::ota;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t TARGET = 0x11223344;
static const char* HW = "Heltec_V4";
static const uint32_t ALL_CODECS = PCES_OTA_CODEC_BIT(CODEC_FULL) | PCES_OTA_CODEC_BIT(CODEC_DETOOLS_SEQUENTIAL);

typedef OtaStoreRam<64 * 1024> Store;

// A store that behaves like the flash ones across a reboot: writes land in RAM, checkpoint() keeps
// everything but the 5-byte trailer (held in RAM until finalize, as OtaStoreFlashNrf52 and an
// OtaStoreFlashEsp32 delta do), finalize() keeps all, and reopen() starts from what was kept.
class FlashLikeStore : public OtaStore {
  static const uint32_t CAP = 64 * 1024;
  static const uint32_t TRAILER = 5;
  uint8_t _ram[CAP];
  uint8_t _flash[CAP];
  uint32_t _total;
public:
  FlashLikeStore() : _total(0) {
    memset(_ram, 0, CAP);
    memset(_flash, 0, CAP);
  }
  bool begin(uint32_t total_size) override {
    if (total_size > CAP) {
      return false;
    }
    _total = total_size;
    memset(_ram, 0xFF, total_size);
    memset(_flash, 0xFF, total_size);
    return true;
  }
  bool write(uint32_t off, const uint8_t* d, uint32_t len) override {
    if ((uint64_t)off + len > _total) {
      return false;
    }
    memcpy(_ram + off, d, len);
    return true;
  }
  bool read(uint32_t off, uint8_t* b, uint32_t len) const override {
    if ((uint64_t)off + len > _total) {
      return false;
    }
    memcpy(b, _ram + off, len);
    return true;
  }
  uint32_t capacity() const override { return CAP; }
  uint32_t staged_size() const override { return _total; }
  void clear() override { _total = 0; }
  void checkpoint() override {
    if (_total > TRAILER) {
      memcpy(_flash, _ram, _total - TRAILER);
    }
  }
  void finalize() override { memcpy(_flash, _ram, _total); }
  bool reopen() override {
    memcpy(_ram, _flash, CAP);   // the reboot: only what reached flash is there
    if (memcmp(_ram, MOTA_MAGIC, 4) != 0) {
      return false;
    }
    uint32_t t = rd_u32le(&_ram[4]);
    if (t < 13 || t > CAP) {
      return false;
    }
    _total = t;
    return true;
  }
  const uint8_t* flash() const { return _flash; }
};

struct Mota {
  std::vector<uint8_t> bytes;
  uint8_t mid[4];
  uint32_t block_count;
  uint32_t block_size;
  uint32_t payload_size;
  const uint8_t* manifest() const { return bytes.data() + 8; }
  const uint8_t* leaves() const { return bytes.data() + 8 + MOTA_MFL; }
  const uint8_t* payload() const { return leaves() + block_count * 4; }
};

// A full image (or a delta with the given base hash) of payload_size pseudo-random bytes.
static Mota makeMota(uint32_t payload_size, uint8_t bsl, uint32_t target, const char* hw,
                     uint8_t codec, const uint8_t* base_hash, uint8_t seed) {
  Mota m;
  m.payload_size = payload_size;
  m.block_size = 1u << bsl;
  m.block_count = (payload_size + m.block_size - 1) / m.block_size;
  std::vector<uint8_t> payload(payload_size);
  uint32_t x = 0x9E3779B9u ^ seed;
  for (uint32_t i = 0; i < payload_size; i++) {
    x = x * 1664525u + 1013904223u;
    payload[i] = (uint8_t)(x >> 24);
  }
  std::vector<uint8_t> leaves(m.block_count * 4);
  for (uint32_t b = 0; b < m.block_count; b++) {
    uint32_t len = m.block_size;
    if ((b + 1) * m.block_size > payload_size) {
      len = payload_size - b * m.block_size;
    }
    merkle_leaf(&leaves[b * 4], &payload[b * m.block_size], len);
  }
  merkle_root(m.mid, leaves.data(), m.block_count);

  uint8_t mf[MOTA_MFL];
  memset(mf, 0, sizeof(mf));
  mf[0] = MOTA_FORMAT_VER;
  mf[1] = (codec == CODEC_FULL) ? MFLAG_FULL : 0;
  mf[2] = HASH_ALGO_SHA256;
  wr_u32le(mf + 3, target);
  wr_u32le(mf + 7, 0x01120000);
  wr_u32le(mf + 11, payload_size);
  wr_u32le(mf + 15, payload_size);
  mf[19] = bsl;
  memcpy(mf + 20, m.mid, 4);
  mh32(mf + 24, payload.data(), payload_size);
  mf[56] = codec;
  memcpy(mf + 57, hw, strlen(hw));
  if (base_hash != NULL) {
    memcpy(mf + MOTA_OFF_BASE_HASH, base_hash, 8);
  }
  memcpy(mf + MOTA_OFF_APPROVAL, APPROVAL_NOT, 4);

  uint32_t total = 8 + MOTA_MFL + m.block_count * 4 + payload_size + 5;
  m.bytes.resize(total);
  memcpy(&m.bytes[0], MOTA_MAGIC, 4);
  wr_u32le(&m.bytes[4], total);
  memcpy(&m.bytes[8], mf, MOTA_MFL);
  memcpy(&m.bytes[8 + MOTA_MFL], leaves.data(), leaves.size());
  memcpy(&m.bytes[8 + MOTA_MFL + leaves.size()], payload.data(), payload_size);
  memcpy(&m.bytes[total - 5], MOTA_TRAILER, 5);
  return m;
}

// The station's side: requests built as Commsol sends them; answers as the handler returns them.
struct Station {
  PcesOta& rx;
  uint8_t out[184];
  int out_len;
  explicit Station(PcesOta& r) : rx(r), out_len(0) {}

  int send(uint8_t op, const uint8_t* mid, const uint8_t* data, size_t n) {
    uint8_t req[160];
    req[0] = op;
    memcpy(&req[1], mid, 4);
    if (n > 0) {
      memcpy(&req[5], data, n);
    }
    CHECK(5 + n <= 142);   // type byte + 142 is the frame limit
    // As decrypted on the node: timestamp + type + request, zero-padded to the 16-byte cipher block.
    size_t len = 5 + n;
    size_t padded = ((4 + 1 + len + 15) / 16) * 16 - 4 - 1;
    memset(&req[len], 0, padded - len);
    out_len = rx.handle(req, padded, out, sizeof(out) - 4);
    return out_len;
  }
  uint8_t status() const { return out[1]; }
  uint8_t state() const { return out[2]; }

  void manifest(const Mota& m) {
    uint8_t d[130];
    for (uint8_t f = 0; f < 2; f++) {
      uint32_t off = f * 128u;
      uint32_t len = MOTA_MFL - off;
      if (len > 128) {
        len = 128;
      }
      d[0] = f;
      d[1] = 2;
      memcpy(&d[2], m.manifest() + off, len);
      send(PCES_OTA_OP_MANIFEST, m.mid, d, 2 + len);
    }
  }
  void leaves(const Mota& m, const uint8_t* leaves) {
    for (uint32_t first = 0; first < m.block_count; first += 32) {
      uint32_t n = m.block_count - first;
      if (n > 32) {
        n = 32;
      }
      uint8_t d[3 + 128];
      wr_u16le(d, (uint16_t)first);
      d[2] = (uint8_t)n;
      memcpy(&d[3], leaves + first * 4, n * 4);
      send(PCES_OTA_OP_LEAVES, m.mid, d, 3 + n * 4);
    }
  }
  // One window: every fragment of the block, the last asking for an answer.
  void block(const Mota& m, uint32_t b, const uint8_t* payload) {
    uint32_t len = m.block_size;
    if ((b + 1) * m.block_size > m.payload_size) {
      len = m.payload_size - b * m.block_size;
    }
    uint32_t frags = (len + 127) / 128;
    for (uint32_t f = 0; f < frags; f++) {
      uint32_t flen = len - f * 128;
      if (flen > 128) {
        flen = 128;
      }
      uint8_t d[3 + 128];
      wr_u16le(d, (uint16_t)b);
      d[2] = (uint8_t)f;
      if (f == frags - 1) {
        d[2] |= PCES_OTA_ANSWER_WANTED;
      }
      memcpy(&d[3], payload + b * m.block_size + f * 128, flen);
      send(PCES_OTA_OP_DATA, m.mid, d, 3 + flen);
    }
  }
};

static PcesOtaSelf makeSelf() {
  PcesOtaSelf self;
  self.fw.valid = true;
  self.fw.target_id = TARGET;
  self.fw.fw_version = 0x01120000;
  self.fw.body_len = 100000;
  for (int i = 0; i < 8; i++) {
    self.fw.body_hash[i] = (uint8_t)(0xA0 + i);
  }
  strcpy(self.fw.hw_id, HW);
  self.boot_state = PCES_OTA_BOOT_NORMAL;
  self.minutes_left = 0;
  return self;
}

static void testRefusals() {
  Store store;
  PcesOtaSelf self = makeSelf();
  PcesOta rx;
  rx.begin(&store, &self, ALL_CODECS);
  Station st(rx);

  Mota wrong_target = makeMota(3000, 10, TARGET + 1, HW, CODEC_FULL, NULL, 1);
  st.manifest(wrong_target);
  CHECK(st.status() == PCES_OTA_BAD_MANIFEST);
  CHECK(rx.state() == PCES_OTA_IDLE);

  Mota wrong_hw = makeMota(3000, 10, TARGET, "RAK4631", CODEC_FULL, NULL, 1);
  st.manifest(wrong_hw);
  CHECK(st.status() == PCES_OTA_BAD_MANIFEST);

  Mota inplace = makeMota(3000, 10, TARGET, HW, CODEC_DETOOLS_INPLACE, self.fw.body_hash, 1);
  st.manifest(inplace);
  CHECK(st.status() == PCES_OTA_BAD_MANIFEST);   // codec not in this platform's mask

  uint8_t other_base[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  Mota wrong_base = makeMota(3000, 10, TARGET, HW, CODEC_DETOOLS_SEQUENTIAL, other_base, 1);
  st.manifest(wrong_base);
  CHECK(st.status() == PCES_OTA_BAD_MANIFEST);   // a delta made from another image

  Mota big_blocks = makeMota(5000, 11, TARGET, HW, CODEC_FULL, NULL, 1);
  st.manifest(big_blocks);
  CHECK(st.status() == PCES_OTA_BAD_MANIFEST);   // 2 KB blocks: more than 8 fragments

  Mota too_big = makeMota(70000, 10, TARGET, HW, CODEC_FULL, NULL, 1);
  st.manifest(too_big);
  CHECK(st.status() == PCES_OTA_NO_FIT);

  Mota good_delta = makeMota(3000, 10, TARGET, HW, CODEC_DETOOLS_SEQUENTIAL, self.fw.body_hash, 1);
  st.manifest(good_delta);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rx.state() == PCES_OTA_LEAVES);

  // Before the leaves no block is taken; with the wrong mid nothing is.
  uint8_t d[4] = { 0, 0, PCES_OTA_ANSWER_WANTED, 0 };
  st.send(PCES_OTA_OP_DATA, good_delta.mid, d, 4);
  CHECK(st.status() == PCES_OTA_BAD_STATE);
  d[2] = 0;
  CHECK(st.send(PCES_OTA_OP_DATA, good_delta.mid, d, 4) == 0);   // not asked: no answer
}

static void testFullTransfer() {
  Store store;
  PcesOtaSelf self = makeSelf();
  PcesOta rx;
  rx.begin(&store, &self, ALL_CODECS);
  Station st(rx);

  // 40 blocks of 1 KB, the last one 300 bytes: its last fragment is 44 bytes.
  Mota m = makeMota(39 * 1024 + 300, 10, TARGET, HW, CODEC_FULL, NULL, 7);
  CHECK(m.block_count == 40);

  st.send(PCES_OTA_OP_INFO, m.mid, NULL, 0);
  CHECK(st.out_len == 45);
  CHECK(st.state() == PCES_OTA_IDLE);
  CHECK(st.out[3] == 1);
  CHECK(rd_u32le(&st.out[4]) == TARGET);

  st.manifest(m);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rx.state() == PCES_OTA_LEAVES);

  // A repeated manifest is harmless.
  st.manifest(m);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rx.state() == PCES_OTA_LEAVES);

  // Leaves with one wrong: the root check fails and they must all be sent again.
  std::vector<uint8_t> bad(m.leaves(), m.leaves() + m.block_count * 4);
  bad[17] ^= 0x40;
  st.leaves(m, bad.data());
  CHECK(st.status() == PCES_OTA_BAD_LEAVES);
  CHECK(rx.leavesHave() == 0);
  CHECK(rx.state() == PCES_OTA_LEAVES);

  st.leaves(m, m.leaves());
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rx.state() == PCES_OTA_RECEIVING);
  CHECK(rd_u16le(&st.out[3]) == 40);

  // Block 0 complete in one window.
  st.block(m, 0, m.payload());
  CHECK(st.out_len == 9);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(st.out[5] == 0xFF);
  CHECK(st.out[6] == 1);
  CHECK(rd_u16le(&st.out[7]) == 1);

  // Block 1 with fragment 3 lost: the answer shows the mask; the next window sends only fragment 3.
  uint8_t d[3 + 128];
  for (uint32_t f = 0; f < 8; f++) {
    if (f == 3) {
      continue;
    }
    wr_u16le(d, 1);
    d[2] = (uint8_t)f;
    if (f == 7) {
      d[2] |= PCES_OTA_ANSWER_WANTED;
    }
    memcpy(&d[3], m.payload() + 1024 + f * 128, 128);
    st.send(PCES_OTA_OP_DATA, m.mid, d, 131);
  }
  CHECK(st.out[5] == (uint8_t)~0x08);
  CHECK(st.out[6] == 0);
  wr_u16le(d, 1);
  d[2] = 3 | PCES_OTA_ANSWER_WANTED;
  memcpy(&d[3], m.payload() + 1024 + 3 * 128, 128);
  st.send(PCES_OTA_OP_DATA, m.mid, d, 131);
  CHECK(st.out[6] == 1);
  CHECK(rx.have() == 2);

  // Block 2 corrupted in transit: dropped (counted), not written, then sent again.
  std::vector<uint8_t> corrupt(m.payload(), m.payload() + m.payload_size);
  corrupt[2 * 1024 + 500] ^= 1;
  st.block(m, 2, corrupt.data());
  CHECK(st.out[6] == 0);
  CHECK(st.out[5] == 0);
  CHECK(rx.drops() == 1);
  st.block(m, 2, m.payload());
  CHECK(st.out[6] == 1);

  // A fragment of the wrong length is refused.
  wr_u16le(d, 3);
  d[2] = 0 | PCES_OTA_ANSWER_WANTED;
  st.send(PCES_OTA_OP_DATA, m.mid, d, 3 + 100);
  CHECK(st.status() == PCES_OTA_BAD_REQUEST);

  // STATUS: blocks 0-2 present.
  uint8_t from[2] = { 0, 0 };
  st.send(PCES_OTA_OP_STATUS, m.mid, from, 2);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rd_u16le(&st.out[3]) == 3);
  CHECK(rd_u16le(&st.out[5]) == 40);
  CHECK(rd_u16le(&st.out[9]) == 40);
  CHECK(st.out[13] == 0x07);
  CHECK(st.out_len == 13 + 5);

  // A partial block is dropped when another block starts: its fragments don't count for the new one.
  for (uint32_t f = 0; f < 4; f++) {
    wr_u16le(d, 3);
    d[2] = (uint8_t)f;
    memcpy(&d[3], m.payload() + 3 * 1024 + f * 128, 128);
    CHECK(st.send(PCES_OTA_OP_DATA, m.mid, d, 131) == 0);
  }
  for (uint32_t f = 4; f < 8; f++) {
    wr_u16le(d, 4);
    d[2] = (uint8_t)f;
    if (f == 7) {
      d[2] |= PCES_OTA_ANSWER_WANTED;
    }
    memcpy(&d[3], m.payload() + 4 * 1024 + f * 128, 128);
    st.send(PCES_OTA_OP_DATA, m.mid, d, 131);
  }
  CHECK(st.out[5] == 0xF0);
  CHECK(st.out[6] == 0);
  CHECK(rx.drops() == 1);

  // The rest out of order, block 39 (short) first.
  st.block(m, 39, m.payload());
  CHECK(st.out[6] == 1);
  for (uint32_t b = 3; b < 39; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  CHECK(st.state() == PCES_OTA_COMPLETE);
  CHECK(rx.have() == 40);

  // The staged container is the .mota, byte for byte, and parses and verifies as one.
  CHECK(store.staged_size() == m.bytes.size());
  CHECK(memcmp(store.data(), m.bytes.data(), m.bytes.size()) == 0);
  MotaManifest parsed;
  CHECK(mota_parse(store.data(), store.staged_size(), parsed));
  CHECK(mota_check_root(parsed));
  CHECK(mota_check_image_hash_full(parsed));

  // A late resend after completion is answered as written.
  st.block(m, 5, m.payload());
  CHECK(st.out[6] == 1);

  // A reboot now: the complete container is adopted as complete (no leaves needed).
  PcesOta rx2;
  rx2.begin(&store, &self, ALL_CODECS);
  CHECK(rx2.state() == PCES_OTA_COMPLETE);
  CHECK(rx2.have() == 40);
}

static void testResumeAfterReboot() {
  Store store;
  PcesOtaSelf self = makeSelf();
  Mota m = makeMota(20 * 1024, 10, TARGET, HW, CODEC_FULL, NULL, 3);
  {
    PcesOta rx;
    rx.begin(&store, &self, ALL_CODECS);
    Station st(rx);
    st.manifest(m);
    st.leaves(m, m.leaves());
    for (uint32_t b = 0; b < 12; b++) {
      st.block(m, b, m.payload());
    }
    CHECK(rx.have() == 12);
  }
  PcesOta rx;
  rx.begin(&store, &self, ALL_CODECS);
  Station st(rx);
  CHECK(rx.state() == PCES_OTA_LEAVES);
  CHECK(rx.have() == 12);
  CHECK(memcmp(rx.mid(), m.mid, 4) == 0);

  st.send(PCES_OTA_OP_INFO, m.mid, NULL, 0);
  CHECK(st.state() == PCES_OTA_LEAVES);
  CHECK(memcmp(&st.out[26], m.mid, 4) == 0);
  CHECK(rd_u16le(&st.out[30]) == 12);
  CHECK(rd_u16le(&st.out[32]) == 20);
  CHECK(rd_u16le(&st.out[34]) == 0);

  // Another firmware is refused while this one is staged; the same one carries on.
  Mota other = makeMota(4096, 10, TARGET, HW, CODEC_FULL, NULL, 9);
  st.manifest(other);
  CHECK(st.status() == PCES_OTA_BUSY);
  st.manifest(m);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(rx.have() == 12);

  st.leaves(m, m.leaves());
  CHECK(rx.state() == PCES_OTA_RECEIVING);
  for (uint32_t b = 12; b < 20; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  CHECK(memcmp(store.data(), m.bytes.data(), m.bytes.size()) == 0);
}

// A reboot mid-transfer on a flash store, then the rest: what reaches flash must be the whole
// container, trailer included, or `ota install` refuses it (tank 2026-12-04, "parse failed").
static void testResumeOnFlashKeepsTheTrailer() {
  FlashLikeStore store;
  PcesOtaSelf self = makeSelf();
  Mota m = makeMota(20 * 1024, 10, TARGET, HW, CODEC_FULL, NULL, 5);
  {
    PcesOta rx;
    rx.begin(&store, &self, ALL_CODECS);
    Station st(rx);
    st.manifest(m);
    st.leaves(m, m.leaves());
    for (uint32_t b = 0; b < 8; b++) {
      st.block(m, b, m.payload());
    }
    CHECK(rx.have() == 8);
  }
  PcesOta rx;
  rx.begin(&store, &self, ALL_CODECS);
  Station st(rx);
  CHECK(rx.state() == PCES_OTA_LEAVES);
  CHECK(rx.have() == 8);
  st.leaves(m, m.leaves());
  CHECK(rx.state() == PCES_OTA_RECEIVING);
  for (uint32_t b = 8; b < 20; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  CHECK(memcmp(store.flash(), m.bytes.data(), m.bytes.size()) == 0);
  MotaManifest parsed;
  CHECK(mota_parse(store.flash(), (uint32_t)m.bytes.size(), parsed));
}

static void testAbort() {
  Store store;
  PcesOtaSelf self = makeSelf();
  Mota m = makeMota(8 * 1024, 10, TARGET, HW, CODEC_FULL, NULL, 4);
  Mota other = makeMota(6 * 1024, 9, TARGET, HW, CODEC_FULL, NULL, 5);
  PcesOta rx;
  rx.begin(&store, &self, ALL_CODECS);
  Station st(rx);
  st.manifest(m);
  st.leaves(m, m.leaves());
  st.block(m, 0, m.payload());
  st.send(PCES_OTA_OP_ABORT, m.mid, NULL, 0);
  CHECK(st.status() == PCES_OTA_OK);
  CHECK(st.state() == PCES_OTA_IDLE);

  // After ABORT a reboot finds nothing to adopt.
  PcesOta rx2;
  rx2.begin(&store, &self, ALL_CODECS);
  CHECK(rx2.state() == PCES_OTA_IDLE);

  // Another firmware, with 512-byte blocks (4 fragments), goes through.
  Station st2(rx2);
  st2.manifest(other);
  CHECK(st2.status() == PCES_OTA_OK);
  st2.leaves(other, other.leaves());
  CHECK(rx2.state() == PCES_OTA_RECEIVING);
  for (uint32_t b = 0; b < other.block_count; b++) {
    st2.block(other, b, other.payload());
  }
  CHECK(rx2.state() == PCES_OTA_COMPLETE);
  CHECK(memcmp(store.data(), other.bytes.data(), other.bytes.size()) == 0);
}

static void testRequestSizes() {
  // DATA: type + op + mid + block + frag + 128 = 137 bytes, within the 143 the frame allows.
  CHECK(1 + 1 + 4 + 2 + 1 + PCES_OTA_FRAG_SIZE <= 143);
  // LEAVES: type + op + mid + first + n + 32 x 4 = 137.
  CHECK(1 + 1 + 4 + 2 + 1 + PCES_OTA_MAX_LEAVES_PER_REQ * 4 <= 143);
  // STATUS answer: tag + header + 10 + 128 bytes of bitmap, within the 167 a reply can carry.
  CHECK(4 + 3 + 10 + PCES_OTA_STATUS_MAX_BITS / 8 <= 167);
}

#ifndef PCES_OTA_TEST_NO_MAIN
int main() {
  testRefusals();
  testFullTransfer();
  testResumeAfterReboot();
  testResumeOnFlashKeepsTheTrailer();
  testAbort();
  testRequestSizes();
  if (fails == 0) {
    printf("test_pcesota: all passed\n");
  }
  return fails == 0 ? 0 : 1;
}
#endif
