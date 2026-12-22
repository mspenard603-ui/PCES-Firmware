#include "AirtimeReserve.h"

#include <string.h>

void AirtimeReserve::clear() {
  memset(_tx, 0, sizeof(_tx));
  memset(_rx, 0, sizeof(_rx));
  _open = 0;
  _started = false;
  _slot_start_ms = 0;
  _last_tx_total = 0;
  _last_rx_total = 0;
  clearCounters();
}

void AirtimeReserve::clearCounters() {
  n_fwd_scoped = 0;
  n_fwd_unscoped = 0;
  n_drop_tx = 0;
  n_drop_channel = 0;
  n_drop_heavy = 0;
  saved_ms = 0;
}

void AirtimeReserve::update(uint32_t now_ms, uint32_t tx_total_ms, uint32_t rx_total_ms) {
  if (!_started) {
    // The counters ran since boot: the first call is a baseline only.
    _started = true;
    _slot_start_ms = now_ms;
    _last_tx_total = tx_total_ms;
    _last_rx_total = rx_total_ms;
    return;
  }

  // Close the slots that ended since the last call. After a whole window or more, every slot is
  // emptied once (the loop stops there).
  uint32_t closed = 0;
  while ((uint32_t)(now_ms - _slot_start_ms) >= RESERVE_SLOT_MS && closed < RESERVE_SLOTS) {
    _slot_start_ms += RESERVE_SLOT_MS;
    _open = (uint8_t)((_open + 1) % RESERVE_SLOTS);
    _tx[_open] = 0;
    _rx[_open] = 0;
    closed++;
  }
  if ((uint32_t)(now_ms - _slot_start_ms) >= RESERVE_SLOT_MS) {
    _slot_start_ms = now_ms;   // a long gap: start the open slot now
  }

  _tx[_open] += tx_total_ms - _last_tx_total;
  _rx[_open] += rx_total_ms - _last_rx_total;
  _last_tx_total = tx_total_ms;
  _last_rx_total = rx_total_ms;
}

uint32_t AirtimeReserve::txUsed() const {
  uint32_t sum = 0;
  for (int i = 0; i < RESERVE_SLOTS; i++) {
    sum += _tx[i];
  }
  return sum;
}

uint32_t AirtimeReserve::channelUsed() const {
  uint32_t sum = txUsed();
  for (int i = 0; i < RESERVE_SLOTS; i++) {
    sum += _rx[i];
  }
  return sum;
}

uint32_t AirtimeReserve::txAllowance(float airtime_factor) {
  if (airtime_factor < 0) {
    airtime_factor = 0;
  }
  return (uint32_t)(RESERVE_WINDOW_MS / (1.0f + airtime_factor));
}

// Where one figure stands after this packet: under half the hard limit, past half of it, or past the
// hard limit. The hard limit is the airtime used at which only the reserve is left free.
enum ReserveZone : uint8_t {
  ZONE_FREE = 0,
  ZONE_HEAVY_FIRST = 1,
  ZONE_FULL = 2,
};

static ReserveZone zoneOf(uint32_t allowance, uint32_t used, uint8_t pct, uint32_t est_ms) {
  uint32_t reserve = (uint32_t)((uint64_t)allowance * pct / 100);
  uint32_t line = allowance - reserve;
  uint64_t after = (uint64_t)used + est_ms;
  if (after > line) {
    return ZONE_FULL;
  }
  if (after > (uint64_t)line * RESERVE_FAIR_FROM_PCT / 100) {
    return ZONE_HEAVY_FIRST;
  }
  return ZONE_FREE;
}

ReserveVerdict AirtimeReserve::checkUnscoped(uint8_t pct, float airtime_factor, uint32_t est_ms, bool heavy) {
  if (pct > RESERVE_MAX_PCT) {
    pct = RESERVE_MAX_PCT;
  }
  if (pct > 0) {
    ReserveZone tx_zone = zoneOf(txAllowance(airtime_factor), txUsed(), pct, est_ms);
    ReserveZone channel_zone = zoneOf(RESERVE_WINDOW_MS, channelUsed(), pct, est_ms);
    if (tx_zone == ZONE_FULL) {
      n_drop_tx++;
      saved_ms += est_ms;
      return RESERVE_DROP_TX;
    }
    if (channel_zone == ZONE_FULL) {
      n_drop_channel++;
      saved_ms += est_ms;
      return RESERVE_DROP_CHANNEL;
    }
    bool heavy_first = tx_zone == ZONE_HEAVY_FIRST || channel_zone == ZONE_HEAVY_FIRST;
    if (heavy_first && heavy) {
      n_drop_heavy++;
      saved_ms += est_ms;
      return RESERVE_DROP_HEAVY;
    }
  }
  n_fwd_unscoped++;
  return RESERVE_PASS;
}
