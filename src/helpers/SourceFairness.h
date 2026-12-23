#pragma once

// Per-source fairness for the airtime reserve (pces.reserve, docs/pces/airtime-reserve_protocol_spec.md). It keeps,
// per source of unscoped floods, what the source asked this repeater to forward over the last minute
// and what was forwarded. A source is over its soft limit (its fair share) when it has been forwarded
// more than twice what the other sources average (and at least FAIR_FLOOR_MS); the reserve drops such a source's
// floods before anyone else's as the load rises, so one chatty node (an advert every few minutes, a
// retry loop, a bot) gives way first.
//
// A source is whatever the packet says about its sender (FairSource): a public key prefix where the
// packet carries the key, otherwise a one-byte hash together with the first relay the flood went
// through. Two senders that share both land in one bucket and share its allowance; nothing is
// blocked outright, and only while the bucket is over its share on a loaded channel. This class only
// keeps the figures; AirtimeReserve::checkUnscoped makes the decision.
//
// The window is the airtime reserve's: RESERVE_SLOTS slots of RESERVE_SLOT_MS, sliding.
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_fairness.cpp).

#include <stdint.h>
#include "AirtimeReserve.h"

#define FAIR_SOURCES        32       // sources tracked at once; the lightest over the hour gives way to a new one
#define FAIR_ID_MAX         4        // bytes of sender identity kept (a key prefix, or one hash byte)
#define FAIR_RELAY_MAX      3        // bytes of the first relay's hash (MeshCore path hashes are 1 to 3)
#define FAIR_HEADROOM       2        // a source may take this many times what the others average
#define FAIR_FLOOR_MS       1500UL   // every source may always use this much airtime in the window

// Persistent sources (the last hour): a source active in most of the last twelve 5-minute slots and
// with a fair share of the hour's unscoped airtime floods steadily, which the one-minute window can't
// see. In the heavy-sources-first stage such a source is held to a smaller share of the hour.
#define PERSIST_SLOTS       12
#define PERSIST_SLOT_MS     300000UL // 5 minutes
#define PERSIST_MIN_SLOTS   9        // persistent: active in at least this many of the twelve slots
#define PERSIST_FLAG_PCT    3        // ... and asking for at least this share of the hour's unscoped airtime
#define PERSIST_CAP_PCT     2        // a persistent source is forwarded at most this share (heavy stage only)
#define PERSIST_UNIT_MS     10       // hour slots count airtime in units of 10 ms (16 bits: up to 655 s)

// What kind of identity a FairSource holds. `get pces.reserve.top` prints each with its label:
// Key, Sndr, Chan, Type.
enum FairKind : uint8_t {
  FAIR_KIND_NONE = 0,
  FAIR_KIND_KEY = 1,         // a public key prefix (adverts, anonymous requests): exact
  FAIR_KIND_SENDER = 2,      // the one-byte source hash of a DM, request, response or PATH
  FAIR_KIND_CHANNEL = 3,     // the one-byte channel hash of a channel message
  FAIR_KIND_TYPE = 4,        // nothing about the sender in the clear: the payload type
};

#define FAIR_LABEL_MAX  4    // characters in the longest label

struct FairSource {
  uint8_t kind;
  uint8_t id_len;
  uint8_t id[FAIR_ID_MAX];
  uint8_t relay_len;                // 0 when the flood came straight from its sender, or for keys
  uint8_t relay[FAIR_RELAY_MAX];

  void clear();
  bool sameAs(const FairSource& other) const;

  // Writes the source as text, such as "Key:1F2E3D4C" or "Sndr:7C>F7" (sender 7C, first relay F7), into
  // buf of at least FAIR_TEXT_SIZE bytes.
  void format(char* buf) const;
};

#define FAIR_TEXT_SIZE  (FAIR_LABEL_MAX + 1 + 2 * FAIR_ID_MAX + 1 + 2 * FAIR_RELAY_MAX + 1)

class SourceFairness {
  struct Entry {
    FairSource source;
    uint16_t demand[RESERVE_SLOTS];      // airtime of the floods it asked us to forward, per slot
    uint16_t forwarded[RESERVE_SLOTS];   // of that, what was let through
    uint16_t hour_demand[PERSIST_SLOTS];      // the same per 5-minute slot, in PERSIST_UNIT_MS
    uint16_t hour_forwarded[PERSIST_SLOTS];
  };
  Entry _entries[FAIR_SOURCES];
  uint8_t _open;                         // index of the open slot
  bool _started;
  uint32_t _slot_start_ms;
  uint32_t _hour_total[PERSIST_SLOTS];   // every unscoped flood's airtime per 5-minute slot, in ms, tracked or not
  uint8_t _hour_open;
  uint32_t _hour_slot_start_ms;

  int find(const FairSource& source) const;
  int findOrAdd(const FairSource& source);

  uint32_t shareFor(const FairSource& source) const;

public:
  SourceFairness() { clear(); }
  void clear();

  // Moves the window and the hour up to now. Call it often (every loop).
  void update(uint32_t now_ms);

  // Whether forwarding one more flood of est_ms airtime would take this source over its soft limit.
  // Changes nothing.
  bool overLimit(const FairSource& source, uint32_t est_ms) const;

  // Counts one flood of est_ms airtime as this source's demand, and as forwarded if it was. Call it
  // for every unscoped flood after the decision, dropped ones too, so a held-back source can't clear
  // its record by being held back.
  void record(const FairSource& source, uint32_t est_ms, bool forwarded);

  // Whether this source is persistent and forwarding one more flood of est_ms airtime would take
  // what it was forwarded over the hour past PERSIST_CAP_PCT of the hour's unscoped airtime.
  // Changes nothing.
  bool overHourShare(const FairSource& source, uint32_t est_ms) const;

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

  // The hour: every unscoped flood's airtime in the last twelve slots (ms), and per source its
  // airtime asked and forwarded (ms), the slots it was active in, and whether it is persistent:
  // active in at least PERSIST_MIN_SLOTS and asking for at least PERSIST_FLAG_PCT of the total.
  uint32_t hourTotal() const;
  uint32_t hourDemandAt(int index) const;
  uint32_t hourForwardedAt(int index) const;
  int hourActiveSlotsAt(int index) const;
  bool persistentAt(int index) const;
  // The rank-th persistent source by its hour demand (rank 0 = the largest), or -1.
  int persistent(int rank) const;
};
