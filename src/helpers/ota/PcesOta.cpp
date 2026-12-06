#include "PcesOta.h"
#include "MotaContainer.h"
#include "MerkleTree.h"
#include "BlockBitmap.h"
#include "OtaByteIO.h"
#include <stdlib.h>
#include <string.h>

using namespace mesh::ota;

// Container layout (PR #2864): MAGIC(4) total(4) manifest(197) leaves(4 per block) payload trailer(5).
static const uint32_t HEADER_SIZE = 8;
static const uint32_t TRAILER_SIZE = 5;
static const uint8_t MANIFEST_FRAGS = (MOTA_MFL + PCES_OTA_FRAG_SIZE - 1) / PCES_OTA_FRAG_SIZE;

// Answer header: version, status, state.
static const int ANSWER_HEADER = 3;

PcesOta::PcesOta() {
  _store = NULL;
  _self = NULL;
  _codec_mask = 0;
  _leaves = NULL;
  _leaf_seen = NULL;
  resetSession();
}

PcesOta::~PcesOta() {
  freeLeaves();
}

void PcesOta::freeLeaves() {
  free(_leaves);
  free(_leaf_seen);
  _leaves = NULL;
  _leaf_seen = NULL;
  _leaves_have = 0;
}

void PcesOta::resetSession() {
  freeLeaves();
  _state = PCES_OTA_IDLE;
  memset(_mid, 0, sizeof(_mid));
  _mf_mask = 0;
  _flags = 0;
  _codec = 0;
  _fw_version = 0;
  _block_size = 0;
  _block_count = 0;
  _payload_size = 0;
  _leaves_off = 0;
  _payload_off = 0;
  _have = 0;
  _block_idx = -1;
  _frag_mask = 0;
  _drops = 0;
  _since_checkpoint = 0;
}

void PcesOta::begin(OtaStore* store, const PcesOtaSelf* self, uint32_t codec_mask) {
  _store = store;
  _self = self;
  _codec_mask = codec_mask;
  resetSession();
  adoptStaged();
}

const char* PcesOta::stateName(uint8_t state) {
  switch (state) {
    case PCES_OTA_IDLE: return "idle";
    case PCES_OTA_MANIFEST: return "manifest";
    case PCES_OTA_LEAVES: return "leaves";
    case PCES_OTA_RECEIVING: return "receiving";
    case PCES_OTA_COMPLETE: return "complete";
    case PCES_OTA_FAILED: return "failed";
  }
  return "?";
}

// A container staged before a reboot: its manifest and the blocks marked present are in the store,
// but the verified leaves were in RAM, so the station sends them again (state "leaves"). A complete
// container needs no leaves: its staged leaves are checked against the root here.
bool PcesOta::adoptStaged() {
  if (_store == NULL || !_store->reopen()) {
    return false;
  }
  uint32_t total = _store->staged_size();
  uint8_t header[HEADER_SIZE];
  if (total < HEADER_SIZE + MOTA_MFL + TRAILER_SIZE || !_store->read(0, header, HEADER_SIZE)) {
    return false;
  }
  if (memcmp(header, MOTA_MAGIC, 4) != 0) {
    return false;
  }
  if (!_store->read(HEADER_SIZE, _mf, MOTA_MFL)) {
    return false;
  }
  MotaManifest m;
  if (!mota_parse_manifest(_mf, MOTA_MFL, m) || !manifestFits(m)) {
    return false;
  }
  uint32_t leaves_off = HEADER_SIZE + MOTA_MFL;
  uint32_t payload_off = leaves_off + m.block_count * 4;
  if ((uint64_t)payload_off + m.payload_size + TRAILER_SIZE != total) {
    return false;
  }
  // The trailer is a fixed constant, written when the transfer began. Flash stores keep it in RAM
  // until finalize (nRF52 and an ESP32 delta), so after a reboot it would be finalized blank and
  // `ota install` would refuse the whole container (tank 2026-12-04: "parse failed"). Write it again.
  if (!_store->write(total - TRAILER_SIZE, MOTA_TRAILER, TRAILER_SIZE)) {
    return false;
  }

  memcpy(_mid, m.merkle_root, PCES_OTA_MID_SIZE);
  _flags = m.flags;
  _codec = m.codec_id;
  _fw_version = m.fw_version;
  _block_size = m.block_size();
  _block_count = m.block_count;
  _payload_size = m.payload_size;
  _leaves_off = leaves_off;
  _payload_off = payload_off;
  _have = 0;
  for (uint32_t i = 0; i < _block_count; i++) {
    if (blockPresent(i)) {
      _have++;
    }
  }
  _state = PCES_OTA_LEAVES;

  if (_have == _block_count) {
    uint8_t* staged = (uint8_t*)malloc(_block_count * 4);
    if (staged == NULL) {
      return true;   // stays in "leaves": sending the leaves completes the check
    }
    uint8_t root[4];
    bool ok = _store->read(_leaves_off, staged, _block_count * 4);
    if (ok) {
      merkle_root(root, staged, _block_count);
      ok = memcmp(root, _mid, 4) == 0;
    }
    free(staged);
    if (ok) {
      _state = PCES_OTA_COMPLETE;
    } else {
      _state = PCES_OTA_FAILED;
    }
  }
  return true;
}

// The checks a manifest must pass before anything is staged: built for this firmware's target and
// hardware, a codec this platform applies, a delta made from the image now running, and blocks of
// 128 to 1024 bytes (whole 128-byte fragments).
bool PcesOta::manifestFits(const MotaManifest& m) const {
  if ((_codec_mask & PCES_OTA_CODEC_BIT(m.codec_id)) == 0) {
    return false;
  }
  if (m.block_size_log2 < PCES_OTA_MIN_BLOCK_LOG2 || m.block_size_log2 > PCES_OTA_MAX_BLOCK_LOG2) {
    return false;
  }
  if (_self == NULL || !_self->fw.valid) {
    return true;   // no EndF identity on the running image: the apply step checks what it can
  }
  if (_self->fw.target_id != 0 && m.target_id != 0 && m.target_id != _self->fw.target_id) {
    return false;
  }
  bool hw_declared = false;
  for (int i = 0; i < MOTA_HW_ID_LEN; i++) {
    if (m.hw_id[i] != 0) {
      hw_declared = true;
    }
  }
  if (hw_declared && _self->fw.hw_id[0] != 0) {
    if (strncmp((const char*)m.hw_id, _self->fw.hw_id, MOTA_HW_ID_LEN) != 0) {
      return false;
    }
  }
  if (!m.is_full()) {
    if (memcmp(m.base_hash, _self->fw.body_hash, 8) != 0) {
      return false;
    }
  }
  return true;
}

// The whole manifest has arrived: check it, then either resume the same firmware already staged or
// stage a new container (header, manifest and trailer written; leaf slots erased = no block present).
uint8_t PcesOta::stageManifest() {
  MotaManifest m;
  if (!mota_parse_manifest(_mf, MOTA_MFL, m)) {
    return PCES_OTA_BAD_MANIFEST;
  }
  if (memcmp(m.merkle_root, _mid, PCES_OTA_MID_SIZE) != 0) {
    return PCES_OTA_BAD_MANIFEST;
  }
  if (!manifestFits(m)) {
    return PCES_OTA_BAD_MANIFEST;
  }

  uint32_t leaves_off = HEADER_SIZE + MOTA_MFL;
  uint32_t payload_off = leaves_off + m.block_count * 4;
  uint32_t total = payload_off + m.payload_size + TRAILER_SIZE;
  if (!_store->plan_layout(m.is_full(), m.image_size, payload_off, m.payload_size)) {
    return PCES_OTA_NO_FIT;
  }
  if (!_store->begin(total)) {
    return PCES_OTA_NO_FIT;
  }
  if (!_store->set_meta_size(payload_off)) {
    return PCES_OTA_NO_FIT;
  }
  uint8_t header[HEADER_SIZE];
  memcpy(header, MOTA_MAGIC, 4);
  wr_u32le(header + 4, total);
  bool ok = _store->write(0, header, HEADER_SIZE);
  ok = ok && _store->write(HEADER_SIZE, _mf, MOTA_MFL);
  ok = ok && _store->write(total - TRAILER_SIZE, MOTA_TRAILER, TRAILER_SIZE);
  if (!ok) {
    return PCES_OTA_IO_ERROR;
  }
  _store->checkpoint();

  _flags = m.flags;
  _codec = m.codec_id;
  _fw_version = m.fw_version;
  _block_size = m.block_size();
  _block_count = m.block_count;
  _payload_size = m.payload_size;
  _leaves_off = leaves_off;
  _payload_off = payload_off;
  _have = 0;
  _state = PCES_OTA_LEAVES;
  return PCES_OTA_OK;
}

// All leaves are in: they must give the manifest's root, and every block already staged (a resumed
// container) must carry the same leaf. Then blocks may come.
uint8_t PcesOta::checkLeaves() {
  uint8_t root[4];
  merkle_root(root, _leaves, _block_count);
  if (memcmp(root, _mid, 4) != 0) {
    memset(_leaf_seen, 0, bitmap_bytes(_block_count));
    _leaves_have = 0;
    return PCES_OTA_BAD_LEAVES;
  }
  for (uint32_t i = 0; i < _block_count; i++) {
    uint8_t staged[4];
    if (!_store->read(_leaves_off + i * 4, staged, 4)) {
      return PCES_OTA_IO_ERROR;
    }
    if (leaf_present(staged, 0) && memcmp(staged, _leaves + i * 4, 4) != 0) {
      _state = PCES_OTA_FAILED;
      return PCES_OTA_BAD_LEAVES;
    }
  }
  if (_have == _block_count) {
    _store->finalize();
    _state = PCES_OTA_COMPLETE;
  } else {
    _state = PCES_OTA_RECEIVING;
  }
  return PCES_OTA_OK;
}

bool PcesOta::blockPresent(uint32_t i) const {
  uint8_t leaf[4];
  if (!_store->read(_leaves_off + i * 4, leaf, 4)) {
    return false;
  }
  return leaf_present(leaf, 0);
}

uint32_t PcesOta::blockLen(uint32_t i) const {
  uint32_t start = i * _block_size;
  if (start + _block_size <= _payload_size) {
    return _block_size;
  }
  return _payload_size - start;
}

uint8_t PcesOta::fragCount(uint32_t i) const {
  return (uint8_t)((blockLen(i) + PCES_OTA_FRAG_SIZE - 1) / PCES_OTA_FRAG_SIZE);
}

// The block being reassembled is complete: it must match its leaf. The payload is written first and
// the leaf after it, so a leaf in the store always means its block is there too.
uint8_t PcesOta::commitBlock() {
  uint32_t i = (uint32_t)_block_idx;
  uint32_t len = blockLen(i);
  uint8_t leaf[4];
  merkle_leaf(leaf, _block, len);
  _block_idx = -1;
  _frag_mask = 0;
  if (memcmp(leaf, _leaves + i * 4, 4) != 0) {
    if (_drops < 0xFFFF) {
      _drops++;
    }
    return PCES_OTA_OK;   // dropped; the station sees it missing and sends it again
  }
  if (!_store->write(_payload_off + i * _block_size, _block, len)) {
    return PCES_OTA_IO_ERROR;
  }
  if (!_store->write(_leaves_off + i * 4, leaf, 4)) {
    return PCES_OTA_IO_ERROR;
  }
  _have++;
  _since_checkpoint++;
  if (_have == _block_count) {
    _store->finalize();
    _state = PCES_OTA_COMPLETE;
  } else if (_since_checkpoint >= PCES_OTA_CHECKPOINT_BLOCKS) {
    _store->checkpoint();
    _since_checkpoint = 0;
  }
  return PCES_OTA_OK;
}

void PcesOta::abort() {
  // Spoil the header so a reboot doesn't adopt the container again. A complete container is already
  // committed to flash and comes back after a reboot; ABORT it again then.
  if (_store != NULL && _state != PCES_OTA_IDLE && _state != PCES_OTA_MANIFEST) {
    uint8_t zero[4] = { 0, 0, 0, 0 };
    if (_store->write(0, zero, 4)) {
      _store->checkpoint();
    }
    _store->clear();
  }
  resetSession();
}

int PcesOta::answer(uint8_t* out, uint8_t status) const {
  out[0] = PCES_OTA_VERSION;
  out[1] = status;
  out[2] = _state;
  return ANSWER_HEADER;
}

// INFO: the running image (from its EndF trailer) and boot state, then the staged session.
int PcesOta::handleInfo(uint8_t* out, size_t cap) {
  const int size = ANSWER_HEADER + 23 + 19;
  if (cap < (size_t)size) {
    return 0;
  }
  int i = answer(out, PCES_OTA_OK);
  bool valid = _self != NULL && _self->fw.valid;
  out[i++] = valid ? 1 : 0;
  if (valid) {
    wr_u32le(&out[i], _self->fw.target_id);
    wr_u32le(&out[i + 4], _self->fw.fw_version);
    memcpy(&out[i + 8], _self->fw.body_hash, 8);
    wr_u32le(&out[i + 16], _self->fw.body_len);
  } else {
    memset(&out[i], 0, 20);
  }
  i += 20;
  out[i++] = _self != NULL ? _self->boot_state : PCES_OTA_BOOT_NORMAL;
  out[i++] = _self != NULL ? _self->minutes_left : 0;

  memcpy(&out[i], _mid, PCES_OTA_MID_SIZE);
  i += PCES_OTA_MID_SIZE;
  wr_u16le(&out[i], (uint16_t)_have);
  wr_u16le(&out[i + 2], (uint16_t)_block_count);
  wr_u16le(&out[i + 4], (uint16_t)_leaves_have);
  wr_u16le(&out[i + 6], _drops);
  i += 8;
  out[i++] = _flags;
  out[i++] = _codec;
  wr_u32le(&out[i], _fw_version);
  i += 4;
  out[i++] = _mf_mask;
  return i;
}

// MANIFEST: [frag][frag_total][bytes]. The same firmware already staged (after a reboot, or a repeated
// manifest) is resumed, not staged again. Another one staged answers busy until ABORT.
int PcesOta::handleManifest(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out) {
  if (n < 3) {
    return answer(out, PCES_OTA_BAD_REQUEST);
  }
  uint8_t frag = d[0];
  uint8_t total = d[1];
  size_t len = n - 2;
  if (total != MANIFEST_FRAGS || frag >= total) {
    return answer(out, PCES_OTA_BAD_REQUEST);
  }
  uint32_t offset = (uint32_t)frag * PCES_OTA_FRAG_SIZE;
  uint32_t expect = MOTA_MFL - offset;
  if (expect > PCES_OTA_FRAG_SIZE) {
    expect = PCES_OTA_FRAG_SIZE;
  }
  if (len < expect) {
    return answer(out, PCES_OTA_BAD_REQUEST);   // longer is the cipher's zero padding
  }

  bool same = memcmp(mid, _mid, PCES_OTA_MID_SIZE) == 0;
  if (_state != PCES_OTA_IDLE && _state != PCES_OTA_MANIFEST) {
    if (same) {
      return answer(out, PCES_OTA_OK);   // already staged: carry on from INFO / STATUS
    }
    return answer(out, PCES_OTA_BUSY);
  }
  if (_state == PCES_OTA_IDLE || !same) {
    memcpy(_mid, mid, PCES_OTA_MID_SIZE);
    _mf_mask = 0;
    _state = PCES_OTA_MANIFEST;
  }
  memcpy(&_mf[offset], &d[2], expect);
  _mf_mask |= (uint8_t)(1u << frag);
  uint8_t all = (uint8_t)((1u << MANIFEST_FRAGS) - 1);
  if (_mf_mask != all) {
    return answer(out, PCES_OTA_OK);
  }
  uint8_t status = stageManifest();
  if (status != PCES_OTA_OK) {
    resetSession();
  }
  return answer(out, status);
}

// LEAVES: [first u16][n (bit 7: answer wanted)][n x leaf]. Answer: leaves received so far.
int PcesOta::handleLeaves(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out) {
  if (n < 3) {
    return answer(out, PCES_OTA_BAD_REQUEST);
  }
  uint16_t first = rd_u16le(d);
  bool wanted = (d[2] & PCES_OTA_ANSWER_WANTED) != 0;
  uint8_t count = d[2] & 0x3F;
  int i = 0;
  uint8_t status = PCES_OTA_OK;
  if (_state != PCES_OTA_LEAVES || memcmp(mid, _mid, PCES_OTA_MID_SIZE) != 0) {
    status = PCES_OTA_BAD_STATE;
  } else if (count == 0 || count > PCES_OTA_MAX_LEAVES_PER_REQ || n < 3 + (size_t)count * 4) {
    status = PCES_OTA_BAD_REQUEST;
  } else if ((uint32_t)first + count > _block_count) {
    status = PCES_OTA_BAD_REQUEST;
  } else {
    if (_leaves == NULL) {
      _leaves = (uint8_t*)malloc(_block_count * 4);
      _leaf_seen = (uint8_t*)calloc(bitmap_bytes(_block_count), 1);
      _leaves_have = 0;
      if (_leaves == NULL || _leaf_seen == NULL) {
        freeLeaves();
        status = PCES_OTA_NO_FIT;
      }
    }
    if (status == PCES_OTA_OK) {
      memcpy(_leaves + (uint32_t)first * 4, &d[3], (size_t)count * 4);
      for (uint32_t k = first; k < (uint32_t)first + count; k++) {
        if (!bitmap_get(_leaf_seen, k)) {
          bitmap_set(_leaf_seen, k, true);
          _leaves_have++;
        }
      }
      if (_leaves_have == _block_count) {
        status = checkLeaves();
        wanted = true;   // the last range always answers: it tells whether the leaves held
      }
    }
  }
  if (!wanted) {
    return 0;   // errors too: unasked answers would cost airtime for each fragment of a window
  }
  i = answer(out, status);
  wr_u16le(&out[i], (uint16_t)_leaves_have);
  return i + 2;
}

// DATA: [block u16][frag (bit 7: answer wanted)][bytes]. Answer: the block's fragments held, whether
// it is written, and blocks present.
int PcesOta::handleData(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out) {
  if (n < 4) {
    return 0;
  }
  uint16_t block = rd_u16le(d);
  bool wanted = (d[2] & PCES_OTA_ANSWER_WANTED) != 0;
  uint8_t frag = d[2] & 0x7F;
  size_t len = n - 3;
  uint8_t status = PCES_OTA_OK;
  bool written = false;

  if (_state == PCES_OTA_COMPLETE && memcmp(mid, _mid, PCES_OTA_MID_SIZE) == 0) {
    written = block < _block_count;
  } else if (_state != PCES_OTA_RECEIVING || memcmp(mid, _mid, PCES_OTA_MID_SIZE) != 0) {
    status = PCES_OTA_BAD_STATE;
  } else if (block >= _block_count || frag >= fragCount(block)) {
    status = PCES_OTA_BAD_REQUEST;
  } else if (blockPresent(block)) {
    written = true;   // a resend of a block already written: nothing to do
  } else {
    uint32_t offset = (uint32_t)frag * PCES_OTA_FRAG_SIZE;
    uint32_t expect = blockLen(block) - offset;
    if (expect > PCES_OTA_FRAG_SIZE) {
      expect = PCES_OTA_FRAG_SIZE;
    }
    if (len < expect) {
      status = PCES_OTA_BAD_REQUEST;   // longer is the cipher's zero padding
    } else {
      if (_block_idx != (int32_t)block) {
        _block_idx = block;   // a new block: the partial one before it is dropped
        _frag_mask = 0;
      }
      memcpy(&_block[offset], &d[3], expect);
      _frag_mask |= (uint8_t)(1u << frag);
      uint8_t all = (uint8_t)((1u << fragCount(block)) - 1);
      if (_frag_mask == all) {
        status = commitBlock();
        written = blockPresent(block);
      }
    }
  }
  if (!wanted) {
    return 0;   // errors too: the fragment asking for an answer reports them
  }
  int i = answer(out, status);
  wr_u16le(&out[i], block);
  uint8_t mask = 0;
  if (written) {
    mask = 0xFF;
  } else if (_block_idx == (int32_t)block) {
    mask = _frag_mask;
  }
  out[i + 2] = mask;
  out[i + 3] = written ? 1 : 0;
  wr_u16le(&out[i + 4], (uint16_t)_have);
  return i + 6;
}

// STATUS: [from u16]. Answer: present, count, from, bits, drops, then a bitmap of up to 1024 blocks.
int PcesOta::handleStatus(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out, size_t cap) {
  int i = 0;
  bool session = _state == PCES_OTA_LEAVES || _state == PCES_OTA_RECEIVING || _state == PCES_OTA_COMPLETE;
  if (n < 2 || !session || memcmp(mid, _mid, PCES_OTA_MID_SIZE) != 0) {
    i = answer(out, n < 2 ? PCES_OTA_BAD_REQUEST : PCES_OTA_BAD_STATE);
    return i;
  }
  uint16_t from = rd_u16le(d);
  uint32_t bits = 0;
  if (from < _block_count) {
    bits = _block_count - from;
  }
  if (bits > PCES_OTA_STATUS_MAX_BITS) {
    bits = PCES_OTA_STATUS_MAX_BITS;
  }
  uint32_t bytes = bitmap_bytes(bits);
  if (cap < (size_t)(ANSWER_HEADER + 10) + bytes) {
    return 0;
  }
  i = answer(out, PCES_OTA_OK);
  wr_u16le(&out[i], (uint16_t)_have);
  wr_u16le(&out[i + 2], (uint16_t)_block_count);
  wr_u16le(&out[i + 4], from);
  wr_u16le(&out[i + 6], (uint16_t)bits);
  wr_u16le(&out[i + 8], _drops);
  i += 10;
  uint8_t* bm = &out[i];
  memset(bm, 0, bytes);
  for (uint32_t k = 0; k < bits; k++) {
    if (blockPresent(from + k)) {
      bitmap_set(bm, k, true);
    }
  }
  return i + (int)bytes;
}

int PcesOta::handleAbort(uint8_t* out) {
  abort();
  return answer(out, PCES_OTA_OK);
}

int PcesOta::handle(const uint8_t* req, size_t len, uint8_t* out, size_t cap) {
  if (_store == NULL || len < 1 + PCES_OTA_MID_SIZE || cap < 16) {
    return 0;
  }
  uint8_t op = req[0];
  const uint8_t* mid = &req[1];
  const uint8_t* d = &req[1 + PCES_OTA_MID_SIZE];
  size_t n = len - 1 - PCES_OTA_MID_SIZE;
  switch (op) {
    case PCES_OTA_OP_INFO: return handleInfo(out, cap);
    case PCES_OTA_OP_MANIFEST: return handleManifest(mid, d, n, out);
    case PCES_OTA_OP_LEAVES: return handleLeaves(mid, d, n, out);
    case PCES_OTA_OP_DATA: return handleData(mid, d, n, out);
    case PCES_OTA_OP_STATUS: return handleStatus(mid, d, n, out, cap);
    case PCES_OTA_OP_ABORT: return handleAbort(out);
  }
  return answer(out, PCES_OTA_BAD_REQUEST);
}
