#pragma once

// Per-source fairness for floods (pces.fair). When the channel is loaded, each source is forwarded at
// most twice what the other sources average (and always at least FAIR_FLOOR_MS), so one chatty node
// (an advert every few minutes, a retry loop, a bot) can't crowd out everyone else. See
// docs/pces/fairness.md.
//
// A source is whatever the packet says about its sender (FairSource): a public key prefix where the
// packet carries the key, otherwise a one-byte hash together with the first relay the flood went
// through. Two senders that share both land in one bucket and share its allowance; nothing is
// blocked outright, and only while the bucket is over its share on a loaded channel.
//
// The window is the airtime reserve's: RESERVE_SLOTS slots of RESERVE_SLOT_MS, sliding.
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_fairness.cpp).

#include <stdint.h>
#include "AirtimeReserve.h"

#define FAIR_SOURCES        32       // sources tracked at once; the lightest gives way to a new one
#define FAIR_ID_MAX         4        // bytes of sender identity kept (a key prefix, or one hash byte)
#define FAIR_RELAY_MAX      3        // bytes of the first relay's hash (MeshCore path hashes are 1 to 3)
#define FAIR_HEADROOM       2        // a source may take this many times what the others average
#define FAIR_FLOOR_MS       1500UL   // every source may always use this much airtime in the window
#define FAIR_MAX_PCT        100

// What kind of identity a FairSource holds. The letters are what `get pces.fair.top` prints.
enum FairKind : uint8_t {
  FAIR_KIND_NONE = 0,
  FAIR_KIND_KEY = 'K',       // a public key prefix (adverts, anonymous requests): exact
  FAIR_KIND_SENDER = 'S',    // the one-byte source hash of a DM, request, response or PATH
  FAIR_KIND_CHANNEL = 'C',   // the one-byte channel hash of a channel message
  FAIR_KIND_TYPE = 'T',      // nothing about the sender in the clear: the payload type
};

struct FairSource {
  uint8_t kind;
  uint8_t id_len;
  uint8_t id[FAIR_ID_MAX];
  uint8_t relay_len;                // 0 when the flood came straight from its sender, or for keys
  uint8_t relay[FAIR_RELAY_MAX];

  void clear();
  bool sameAs(const FairSource& other) const;

  // Writes the source as text, such as "K:1F2E3D4C" or "S:7C>F7" (sender 7C, first relay F7), into
  // buf of at least FAIR_TEXT_SIZE bytes.
  void format(char* buf) const;
};

#define FAIR_TEXT_SIZE  (2 + 2 * FAIR_ID_MAX + 1 + 2 * FAIR_RELAY_MAX + 1)

enum FairVerdict : uint8_t {
  FAIR_PASS = 0,
  FAIR_DROP = 1,
};

class SourceFairness {
  struct Entry {
    FairSource source;
    uint16_t demand[RESERVE_SLOTS];      // airtime of the floods it asked us to forward, per slot
    uint16_t forwarded[RESERVE_SLOTS];   // of that, what this check let through
  };
  Entry _entries[FAIR_SOURCES];
  uint8_t _open;                         // index of the open slot
  bool _started;
  uint32_t _slot_start_ms;

  int find(const FairSource& source) const;
  int findOrAdd(const FairSource& source);

public:
  // Counters since boot (RAM only).
  uint32_t n_pass;
  uint32_t n_drop;
  uint32_t saved_ms;      // estimated airtime of the dropped floods

  SourceFairness() { clear(); }
  void clear();

  // Moves the window up to now. Call it often (every loop).
  void update(uint32_t now_ms);

  // A flood from this source that an earlier check dropped: it still counts as the source's demand.
  void noteDemand(const FairSource& source, uint32_t est_ms);

  // The decision for one flood of est_ms airtime. loaded says whether the channel is over the
  // operator's load line; when it isn't, every flood passes (and is counted).
  FairVerdict check(const FairSource& source, uint32_t est_ms, bool loaded);

  int activeSources() const;       // sources with any demand in the window
  uint32_t totalDemand() const;

  // What the source at index may be forwarded in the window now: FAIR_HEADROOM times the average
  // demand of the other active sources, at least FAIR_FLOOR_MS. With no other source, no limit.
  // Measured against the others, so a source's own flooding doesn't raise its own limit.
  uint32_t shareAt(int index) const;

  // The rank-th busiest source by demand (rank 0 = busiest), or -1. Its figures by index:
  int busiest(int rank) const;
  const FairSource& sourceAt(int index) const { return _entries[index].source; }
  uint32_t demandAt(int index) const;
  uint32_t forwardedAt(int index) const;
};
