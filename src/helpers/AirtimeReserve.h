#pragma once

// Airtime reserve for region-scoped floods (pces.reserve). Under load a repeater drops unscoped floods
// (no region code) before scoped ones, so traffic between nodes that set a region keeps its airtime.
// Idea from ACETyr's forward filter (fwd.scoped.reserve); see docs/pces/airtime-reserve_protocol_spec.md for what is the
// same and what differs.
//
// Load is measured two ways over the last minute, and an unscoped flood is dropped when either
// leaves less than the reserve free:
// - own TX: this node's transmit airtime against its duty-cycle allowance for the window
//   (60 s / (1 + af)). This is what limits a node at a low duty cycle (af 9 = 10 %).
// - channel: this node's transmit airtime plus the airtime of the packets it decoded, against the
//   whole window. This is what fills first at MeshCore's default af 1 (50 %), where a repeater
//   rarely comes near its own allowance.
// Scoped floods and direct packets are never dropped here. A reserve of 0 (the default) does nothing.
//
// Heavy sources first: from RESERVE_FAIR_FROM_PCT of the hard limit, an unscoped flood whose source
// is over its soft limit (its fair share: SourceFairness, decided by the caller) is dropped already;
// past the hard limit every unscoped flood is. So as the load rises, the busiest unscoped senders give way first.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_reserve.cpp).

#include <stdint.h>

#define RESERVE_SLOTS        6
#define RESERVE_SLOT_MS      10000UL
#define RESERVE_WINDOW_MS    (RESERVE_SLOTS * RESERVE_SLOT_MS)   // the last 50 to 60 s
#define RESERVE_MAX_PCT      100
#define RESERVE_FAIR_FROM_PCT 50   // heavy sources are held back from half the hard limit

// Why an unscoped flood was dropped.
enum ReserveVerdict : uint8_t {
  RESERVE_PASS = 0,
  RESERVE_DROP_TX = 1,        // own TX near the duty-cycle allowance
  RESERVE_DROP_CHANNEL = 2,   // channel near full
  RESERVE_DROP_HEAVY = 3,     // past half the hard limit, and its source over its soft limit
};

class AirtimeReserve {
  // Airtime per 10 s slot, the open slot last: a sliding window, so a burst just after a slot turns
  // over still counts (ACETyr's window is a tumbling 60 s one).
  uint32_t _tx[RESERVE_SLOTS];
  uint32_t _rx[RESERVE_SLOTS];
  uint8_t _open;               // index of the open slot
  bool _started;
  uint32_t _slot_start_ms;
  uint32_t _last_tx_total, _last_rx_total;

public:
  // Counters since boot or the last `clear stats` (RAM only: writing them to flash per packet would
  // wear it).
  uint32_t n_fwd_scoped;
  uint32_t n_fwd_unscoped;
  uint32_t n_drop_tx;
  uint32_t n_drop_channel;
  uint32_t n_drop_heavy;
  uint32_t saved_ms;           // estimated airtime of the dropped floods

  AirtimeReserve() { clear(); }
  void clear();
  // Zeroes the counters only. The window keeps its airtime, so the reserve goes on deciding as before.
  void clearCounters();

  // Brings the window up to now from the firmware's cumulative airtime counters (they may wrap:
  // only differences are used). Call it often (every loop); calling it late puts the airtime of the
  // gap in the open slot.
  void update(uint32_t now_ms, uint32_t tx_total_ms, uint32_t rx_total_ms);

  uint32_t txUsed() const;        // own transmit airtime in the window
  uint32_t channelUsed() const;   // own transmit airtime plus decoded packets' airtime in the window

  // Own TX allowance for the window at a duty cycle of 1 / (1 + airtime_factor).
  static uint32_t txAllowance(float airtime_factor);

  // The decision for one unscoped flood of est_ms airtime, with pct % reserved. heavy says whether
  // its source is over its soft limit (SourceFairness::overLimit). Counts it.
  ReserveVerdict checkUnscoped(uint8_t pct, float airtime_factor, uint32_t est_ms, bool heavy = false);
  void countScoped() { n_fwd_scoped++; }
};
