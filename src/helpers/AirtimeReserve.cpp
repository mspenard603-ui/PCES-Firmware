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
  n_fwd_scoped = 0;
  n_fwd_unscoped = 0;
  n_drop_tx = 0;
  n_drop_channel = 0;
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

static uint32_t percentOf(uint32_t used, uint32_t allowance) {
  if (allowance == 0) {
    return 100;
  }
  uint32_t pct = (uint32_t)((uint64_t)used * 100 / allowance);
  if (pct > 100) {
    pct = 100;
  }
  return pct;
}

uint8_t AirtimeReserve::loadPct(float airtime_factor) const {
  uint32_t tx_pct = percentOf(txUsed(), txAllowance(airtime_factor));
  uint32_t channel_pct = percentOf(channelUsed(), RESERVE_WINDOW_MS);
  if (tx_pct > channel_pct) {
    return (uint8_t)tx_pct;
  }
  return (uint8_t)channel_pct;
}

// True when what is left of the allowance after this packet would cut into the reserve.
static bool cutsIntoReserve(uint32_t allowance, uint32_t used, uint8_t pct, uint32_t est_ms) {
  uint32_t remaining = 0;
  if (allowance > used) {
    remaining = allowance - used;
  }
  uint32_t reserve = (uint32_t)((uint64_t)allowance * pct / 100);
  return remaining < (uint64_t)reserve + est_ms;
}

ReserveVerdict AirtimeReserve::checkUnscoped(uint8_t pct, float airtime_factor, uint32_t est_ms) {
  if (pct > RESERVE_MAX_PCT) {
    pct = RESERVE_MAX_PCT;
  }
  if (pct > 0) {
    if (cutsIntoReserve(txAllowance(airtime_factor), txUsed(), pct, est_ms)) {
      n_drop_tx++;
      saved_ms += est_ms;
      return RESERVE_DROP_TX;
    }
    if (cutsIntoReserve(RESERVE_WINDOW_MS, channelUsed(), pct, est_ms)) {
      n_drop_channel++;
      saved_ms += est_ms;
      return RESERVE_DROP_CHANNEL;
    }
  }
  n_fwd_unscoped++;
  return RESERVE_PASS;
}
