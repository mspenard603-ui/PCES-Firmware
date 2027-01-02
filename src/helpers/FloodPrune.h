#pragma once

// Flood pruning (prune): floods that reach this repeater from a listed neighbor are not relayed.
// Off by default; modes off, count (counted, nothing dropped) and on.
//
// A PCES server that knows the links around this repeater can tell which neighbors already reach
// everyone this repeater's relay would reach. A flood whose last hop (the newest hash in its path, the
// node this repeater heard it from) is such a neighbor gains nothing from a second transmission here.
// The server works the list out from its link data; an admin sets it (prune.from). Nothing is asked
// of the server while packets arrive.
//
// Rules:
// - Floods only, and only those with at least one hop in their path. A flood with an empty path came
//   straight from its sender (often a companion), which this repeater may be the only one to reach.
// - Hops are listed by 2 or 3 bytes. A flood matches when its path hashes are at least as wide as the
//   listed hop and its last hop starts with it. Floods with 1-byte path hashes never match: one byte
//   doesn't tell neighbors apart.
// - The list lapses prune.expire hours after it was set (default 48, 0: never), so a list nobody
//   refreshes stops pruning by itself. With a lapse set, the list needs this repeater's clock.
//
// Purge on hear (v1.1.11): a listed neighbor's copy heard while this repeater's own relay of the same
// flood is still queued drops that relay too. The list says that neighbor's transmission reaches
// everyone this repeater serves; whether its copy comes first or while the relay waits, the relay adds
// nothing. Stock MeshCore leaves a queued relay in place when a duplicate is heard. Only a listed
// neighbor's copy counts, and only one actually heard: if that neighbor misses a flood or is down, the
// relay goes out as usual.
//
// The listener the server can't see (one that hears this repeater but never transmits through it) is
// not handled here: that is the open question this test is meant to inform.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_floodprune.cpp).
// Proposal: docs/pces/flood-prune_protocol_spec.md.

#include <stdint.h>
#include <stddef.h>
#include "PacketGuard.h"   // GuardMode: off, count, on

#define PRUNE_MAX_HOPS       16        // neighbors listed
#define PRUNE_HOP_MAX_BYTES  3         // the widest path hash
#define PRUNE_HOP_MIN_BYTES  2         // 1-byte hashes don't tell neighbors apart
#define PRUNE_EXPIRE_H_DEF   48        // hours a list lasts unless set again
#define PRUNE_EXPIRE_H_MAX   720       // 30 days
#define PRUNE_LIST_TEXT_MAX  (PRUNE_MAX_HOPS * (2 * PRUNE_HOP_MAX_BYTES + 1) + 1)
// Saved form: mode, lapse hours (2), set time (4), hop count, then per hop its length and 3 bytes.
#define PRUNE_SAVED_HEADER   8
#define PRUNE_SAVED_MAX      (PRUNE_SAVED_HEADER + PRUNE_MAX_HOPS * (1 + PRUNE_HOP_MAX_BYTES))
// This repeater's clock counts as set from 2026-01-01 on (as in PacketGuard.h).
#define PRUNE_CLOCK_SET      1767225600UL

struct PruneHop {
  uint8_t hop[PRUNE_HOP_MAX_BYTES];
  uint8_t len;         // 2 or 3
  uint16_t matched;    // floods from it that matched, saturating
};

enum PruneSetResult {
  PRUNE_SET_OK = 0,
  PRUNE_SET_BAD_LIST = -1,     // not 2- or 3-byte hex hashes, or too many
  PRUNE_SET_NO_CLOCK = -2,     // a lapse is set but the clock isn't
};

// Why a list with pruning switched on isn't pruning.
enum PruneState {
  PRUNE_ACTIVE = 0,
  PRUNE_MODE_OFF,
  PRUNE_NO_HOPS,
  PRUNE_EXPIRED,
  PRUNE_CLOCK_NOT_SET,
};

class FloodPrune {
  PruneHop _hops[PRUNE_MAX_HOPS];
  uint8_t _n;
  GuardMode _mode;
  uint16_t _expire_h;
  uint32_t _set_at;        // clock time the list was set; 0: unknown
  uint32_t _matched;
  uint32_t _dropped;
  uint32_t _queued;        // listed neighbors' copies heard while this repeater's relay was queued
  uint32_t _purged;        // of those, the relay dropped (mode on)

  // The entry a flood's last hop matches (*hop_count* hops of *hash_size* bytes in *path*), counted
  // against it; NULL when none does or the list isn't in force.
  PruneHop* match(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now);

public:
  FloodPrune();

  void setMode(GuardMode mode) { _mode = mode; }
  GuardMode mode() const { return _mode; }

  // 0 (never) to PRUNE_EXPIRE_H_MAX; false for anything else. Doesn't restart the list's time.
  bool setExpireHours(uint16_t hours);
  uint16_t expireHours() const { return _expire_h; }

  // "8806,A18A" (hex, case ignored, comma-separated), or "" / "none" for no hops. Restarts the list's
  // time at *now*. -> a PruneSetResult; the list is unchanged unless it is PRUNE_SET_OK.
  int setList(const char* text, uint32_t now);
  int count() const { return _n; }
  const PruneHop& hop(int i) const { return _hops[i]; }
  uint32_t setAt() const { return _set_at; }

  PruneState state(uint32_t now) const;
  // Seconds until the list lapses; 0 when it has, or when no lapse is set (see expireHours).
  uint32_t secondsLeft(uint32_t now) const;

  // A flood about to be relayed, with *hop_count* hops of *hash_size* bytes in *path*. Counts a match.
  // -> true when it is not to be relayed (a match, mode on).
  bool blocks(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now);

  // A copy heard while this repeater's own relay of the same flood waits in the queue (see isOwnRelay,
  // sameFlood). Counts a match. -> true when the queued relay is to be dropped (a match, mode on).
  bool purges(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now);

  // Whether a queued packet is this repeater's relay of a flood: a flood whose path ends with
  // *self_hash*. Floods this repeater originates have an empty path and never are.
  static bool isOwnRelay(bool is_flood, const uint8_t* path, uint8_t hop_count, uint8_t hash_size,
                         const uint8_t* self_hash);
  // Whether two packets carry the same flood: same payload type, length and bytes.
  static bool sameFlood(uint8_t type_a, const uint8_t* payload_a, int len_a,
                        uint8_t type_b, const uint8_t* payload_b, int len_b);

  uint32_t matched() const { return _matched; }
  uint32_t dropped() const { return _dropped; }
  uint32_t queued() const { return _queued; }
  uint32_t purged() const { return _purged; }
  void clearCounts();

  // "8806,A18A", or "none". At most *room* - 1 characters.
  void formatList(char* out, size_t room) const;
  // "8806 12, A18A 3": the hops with matches, most first, at most *room* - 1 characters.
  void formatCounts(char* out, size_t room) const;

  // The settings and the list (not the counts), for the file system. -> bytes written.
  size_t save(uint8_t* out, size_t room) const;
  // From save's bytes; a short or damaged record leaves everything off and empty (false).
  bool restore(const uint8_t* data, size_t len);
};
