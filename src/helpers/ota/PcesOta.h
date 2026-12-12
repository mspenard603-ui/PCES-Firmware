#pragma once

// Firmware updates over the mesh, receiving side: request type 0x1E from an admin client, sent direct
// by one station along a route it chose, at a pace it sets. The station holds the whole `.mota`
// (PR #2864's container) and pushes it in this order: the manifest, the merkle leaves, then the
// payload blocks. Each block is checked against its leaf when it is complete and written to the
// staging store; the leaf written after it marks it present, so progress survives a reboot.
// Installing is not a request: it is the CLI command `ota install`.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_pcesota.cpp).
// Spec: docs/pces/ota_protocol_spec.md.

#include <stdint.h>
#include <stddef.h>
#include "OtaStore.h"
#include "FirmwareInfo.h"
#include "MotaContainer.h"

#define REQ_TYPE_PCES_OTA         0x1E

// Operations (the byte after the request type).
#define PCES_OTA_OP_INFO          0x00
#define PCES_OTA_OP_MANIFEST      0x01
#define PCES_OTA_OP_LEAVES        0x02
#define PCES_OTA_OP_DATA          0x03
#define PCES_OTA_OP_STATUS        0x04
#define PCES_OTA_OP_ABORT         0x05

// Answer status.
#define PCES_OTA_OK               0
#define PCES_OTA_BAD_STATE        1   // the operation doesn't fit the session's state
#define PCES_OTA_BAD_MANIFEST     2   // wrong target, hardware, codec, base image or block size
#define PCES_OTA_NO_FIT           3   // the container doesn't fit the staging store
#define PCES_OTA_BAD_LEAVES       4   // the leaves don't give the manifest's merkle root
#define PCES_OTA_IO_ERROR         5   // the staging store refused a write
#define PCES_OTA_BUSY             6   // another firmware is staged: ABORT it first
#define PCES_OTA_BAD_REQUEST      7   // malformed request (length, mid, ranges)

// Session states.
#define PCES_OTA_IDLE             0
#define PCES_OTA_MANIFEST         1   // manifest fragments arriving
#define PCES_OTA_LEAVES           2   // container staged, leaves arriving
#define PCES_OTA_RECEIVING        3   // leaves verified, blocks arriving
#define PCES_OTA_COMPLETE         4   // every block present and checked
#define PCES_OTA_FAILED           5   // staged data disagrees with the verified leaves: ABORT

#define PCES_OTA_VERSION          1
#define PCES_OTA_MID_SIZE         4
#define PCES_OTA_FRAG_SIZE        128  // data bytes per DATA or MANIFEST fragment
#define PCES_OTA_MAX_BLOCK        1024 // largest block, 8 fragments
#define PCES_OTA_MIN_BLOCK_LOG2   7
#define PCES_OTA_MAX_BLOCK_LOG2   10
#define PCES_OTA_MAX_LEAVES_PER_REQ 32
#define PCES_OTA_STATUS_MAX_BITS  1024 // blocks covered by one STATUS answer (128 bytes of bitmap)
#define PCES_OTA_ANSWER_WANTED    0x80 // flag bit in DATA's fragment byte and LEAVES' count byte
#define PCES_OTA_CHECKPOINT_BLOCKS 1   // persist progress after every block (blocks come minutes apart)

// Codecs the platform can apply, as a bit mask of (1 << codec id).
#define PCES_OTA_CODEC_BIT(c)     (1u << (c))

// What the node knows about its own running image and its boot state (filled by the firmware).
struct PcesOtaSelf {
  mesh::ota::SelfFwInfo fw;   // from the EndF trailer; fw.valid false if the image has none
  uint8_t boot_state;         // PCES_OTA_BOOT_*
  uint8_t minutes_left;       // pending verify: minutes until it rolls back by itself
};

#define PCES_OTA_BOOT_NORMAL      0
#define PCES_OTA_BOOT_PENDING     1   // new image running, not yet confirmed
#define PCES_OTA_BOOT_ROLLED_BACK 2   // the last new image was rolled back
#define PCES_OTA_BOOT_INSTALL_FAILED 3   // nRF52: the bootloader refused or failed the last install

class PcesOta {
  mesh::ota::OtaStore* _store;
  const PcesOtaSelf* _self;
  uint32_t _codec_mask;

  uint8_t _state;
  uint8_t _mid[PCES_OTA_MID_SIZE];

  // Manifest reassembly.
  uint8_t _mf[mesh::ota::MOTA_MFL];
  uint8_t _mf_mask;

  // Geometry of the staged container.
  uint8_t _flags;
  uint8_t _codec;
  uint32_t _fw_version;
  uint32_t _block_size;
  uint32_t _block_count;
  uint32_t _payload_size;
  uint32_t _leaves_off;       // container offset of the staged leaf slots (the present markers)
  uint32_t _payload_off;
  uint32_t _have;             // blocks present

  // Verified leaves, kept in RAM (4 bytes per block), and which of them have arrived.
  uint8_t* _leaves;
  uint8_t* _leaf_seen;
  uint32_t _leaves_have;

  // The one block being reassembled.
  uint8_t _block[PCES_OTA_MAX_BLOCK];
  int32_t _block_idx;         // -1: none
  uint8_t _frag_mask;

  uint16_t _drops;            // blocks dropped because they didn't match their leaf
  uint16_t _since_checkpoint;

  void freeLeaves();
  void resetSession();
  bool adoptStaged();
  bool manifestFits(const mesh::ota::MotaManifest& m) const;
  uint8_t stageManifest();
  uint8_t checkLeaves();
  bool blockPresent(uint32_t i) const;
  uint32_t blockLen(uint32_t i) const;
  uint8_t fragCount(uint32_t i) const;
  uint8_t commitBlock();

  int answer(uint8_t* out, uint8_t status) const;
  int handleInfo(uint8_t* out, size_t cap);
  int handleManifest(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out);
  int handleLeaves(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out);
  int handleData(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out);
  int handleStatus(const uint8_t* mid, const uint8_t* d, size_t n, uint8_t* out, size_t cap);
  int handleAbort(uint8_t* out);
public:
  PcesOta();
  ~PcesOta();

  // At boot: adopts a container left staged before a reboot (its leaves must be sent again).
  void begin(mesh::ota::OtaStore* store, const PcesOtaSelf* self, uint32_t codec_mask);

  // One request: the bytes after the request type (op, mid, op data). The length may include the
  // cipher's zero padding, so every length is taken from the request's own fields or the geometry. Writes the answer (without the
  // 4-byte tag the caller puts first) to out and returns its length, or 0 for no answer.
  int handle(const uint8_t* req, size_t len, uint8_t* out, size_t cap);

  void abort();               // drops the session and leaves the staged container unusable

  uint8_t state() const { return _state; }
  const uint8_t* mid() const { return _mid; }
  uint32_t have() const { return _have; }
  uint32_t blockCount() const { return _block_count; }
  uint32_t leavesHave() const { return _leaves_have; }
  uint32_t fwVersion() const { return _fw_version; }
  bool isFull() const { return (_flags & mesh::ota::MFLAG_FULL) != 0; }
  bool isSigned() const { return (_flags & mesh::ota::MFLAG_SIGNED) != 0; }
  uint16_t drops() const { return _drops; }

  static const char* stateName(uint8_t state);
};
