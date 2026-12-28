#include "StandbyWatch.h"
#include <math.h>
#include <string.h>

// Floods in the recent table
static const uint8_t FLOOD_EMPTY = 0;
static const uint8_t FLOOD_WAITING = 1;
static const uint8_t FLOOD_SETTLED = 2;

StandbyWatch::StandbyWatch() {
  memset(_primary, 0, sizeof(_primary));
  memset(_primary_key, 0, sizeof(_primary_key));
  _set = false;
  _pinned = false;
  _floods = STANDBY_FLOODS_ALL;
  _window_s = STANDBY_WINDOW_S_DEF;
  _ratio_pct = STANDBY_RATIO_PCT_DEF;
  _n = STANDBY_N_DEF;
  _margin_db = STANDBY_MARGIN_DB_DEF;
  _advert_h = 0;
  _recover_min = STANDBY_RECOVER_MIN_DEF;
  _rng = 1;
  resetState(0);
  clearCounters();
}

void StandbyWatch::resetState(uint32_t now_ms) {
  _active = true;
  _why = STANDBY_WHY_START;
  _since_ms = now_ms;
  _pending_takeover_ms = 0;
  _pending_why = 0;
  _healthy_since_ms = 0;
  _floods_since_healthy = 0;
  memset(_recent, 0, sizeof(_recent));
  memset(_ring, 0, sizeof(_ring));
  _ring_pos = 0;
  _ring_len = 0;
  _base_relayed = 0;
  _base_heard = 0;
  _base_t_ms = now_ms;
  _has_margin = false;
  _margin = 0;
  _margin_low_since_ms = 0;
  _advert_heard = false;
  _advert_ms = 0;
  _advert_ts = 0;
}

void StandbyWatch::clearCounters() {
  _relayed = 0;
  _missed = 0;
  _held = 0;
  _changes = 0;
}

void StandbyWatch::setPrimary(const uint8_t* key4, uint32_t now_ms) {
  if (key4 == NULL) {
    memset(_primary, 0, sizeof(_primary));
    _set = false;
  } else {
    memcpy(_primary, key4, STANDBY_KEY_BYTES);
    _set = true;
  }
  memset(_primary_key, 0, sizeof(_primary_key));
  _pinned = false;
  resetState(now_ms);
}

bool StandbyWatch::pinPrimary(const uint8_t* full_key) {
  if (!_set) return false;
  if (memcmp(full_key, _primary, STANDBY_KEY_BYTES) != 0) return false;
  memcpy(_primary_key, full_key, STANDBY_FULL_KEY_BYTES);
  _pinned = true;
  return true;
}

bool StandbyWatch::isPrimaryKey(const uint8_t* pub_key) const {
  if (!_set) return false;
  if (_pinned) {
    return memcmp(pub_key, _primary_key, STANDBY_FULL_KEY_BYTES) == 0;
  }
  return memcmp(pub_key, _primary, STANDBY_KEY_BYTES) == 0;
}

bool StandbyWatch::setWindow(int s) {
  if (s < 1 || s > STANDBY_WINDOW_S_MAX) return false;
  _window_s = (uint8_t)s;
  return true;
}

bool StandbyWatch::setRatio(int pct) {
  if (pct < STANDBY_RATIO_PCT_MIN || pct > STANDBY_RATIO_PCT_MAX) return false;
  _ratio_pct = (uint8_t)pct;
  return true;
}

bool StandbyWatch::setN(int n) {
  if (n < STANDBY_N_MIN || n > STANDBY_N_MAX) return false;
  _n = (uint8_t)n;
  // The outcomes kept so far may be more than the new N; the ratio is taken over the last N only.
  return true;
}

bool StandbyWatch::setMargin(int db) {
  if (db < -STANDBY_MARGIN_DB_LIMIT || db > STANDBY_MARGIN_DB_LIMIT) return false;
  _margin_db = (int8_t)db;
  return true;
}

bool StandbyWatch::setRecover(int minutes) {
  if (minutes < STANDBY_RECOVER_MIN_MIN || minutes > STANDBY_RECOVER_MIN_MAX) return false;
  _recover_min = (uint16_t)minutes;
  return true;
}

bool StandbyWatch::isPrimaryHash(const uint8_t* hash, uint8_t len) const {
  if (!_set || len == 0 || len > STANDBY_KEY_BYTES) return false;
  return memcmp(hash, _primary, len) == 0;
}

StandbyFlood* StandbyWatch::find(const uint8_t* hash) {
  for (int i = 0; i < STANDBY_PENDING; i++) {
    if (_recent[i].state != FLOOD_EMPTY && memcmp(_recent[i].hash, hash, STANDBY_HASH_BYTES) == 0) {
      return &_recent[i];
    }
  }
  return NULL;
}

// A free slot, else the oldest settled flood's, else the oldest waiting one's (which then counts as
// neither relayed nor missed).
StandbyFlood* StandbyWatch::slotFor(uint32_t now_ms) {
  StandbyFlood* oldest_settled = NULL;
  StandbyFlood* oldest_waiting = NULL;
  for (int i = 0; i < STANDBY_PENDING; i++) {
    StandbyFlood* f = &_recent[i];
    if (f->state == FLOOD_EMPTY) return f;
    if (f->state == FLOOD_SETTLED) {
      if (oldest_settled == NULL || now_ms - f->t_ms > now_ms - oldest_settled->t_ms) {
        oldest_settled = f;
      }
    } else {
      if (oldest_waiting == NULL || now_ms - f->t_ms > now_ms - oldest_waiting->t_ms) {
        oldest_waiting = f;
      }
    }
  }
  if (oldest_settled != NULL) return oldest_settled;
  return oldest_waiting;
}

void StandbyWatch::ageBaseline(uint32_t now_ms) {
  uint32_t elapsed_ms = now_ms - _base_t_ms;
  if (elapsed_ms == 0) return;
  float d = powf(2.0f, -((float)elapsed_ms / 1000.0f) / (float)STANDBY_BASE_HALF_LIFE_S);
  _base_relayed *= d;
  _base_heard *= d;
  _base_t_ms = now_ms;
}

void StandbyWatch::addOutcome(bool relayed, uint32_t now_ms) {
  if (relayed) {
    _relayed++;
  } else {
    _missed++;
  }

  uint8_t byte = _ring_pos / 8;
  uint8_t bit = 1 << (_ring_pos % 8);
  if (relayed) {
    _ring[byte] |= bit;
  } else {
    _ring[byte] &= ~bit;
  }
  _ring_pos = (_ring_pos + 1) % STANDBY_RING_MAX;
  if (_ring_len < STANDBY_RING_MAX) {
    _ring_len++;
  }

  // The baseline learns while the primary is taken as healthy: in standby, or active since the start
  // (before any failure). After a failure it is frozen, so a failed primary doesn't become the norm.
  bool learning = !_active || _why == STANDBY_WHY_START;
  if (learning) {
    ageBaseline(now_ms);
    _base_heard += 1.0f;
    if (relayed) {
      _base_relayed += 1.0f;
    }
  }
  if (_healthy_since_ms != 0) {
    _floods_since_healthy++;
  }
}

void StandbyWatch::onFlood(const uint8_t* hash, const uint8_t* path, uint8_t hop_count, uint8_t hash_size,
                           uint32_t now_ms) {
  if (!_set) return;

  // The primary relayed it when it is this copy's sender or anywhere earlier in the path (it relayed
  // the flood before the copy heard here).
  bool by_primary = false;
  for (int i = 0; i < hop_count; i++) {
    if (isPrimaryHash(&path[i * hash_size], hash_size)) {
      by_primary = true;
      break;
    }
  }

  StandbyFlood* f = find(hash);
  if (f != NULL) {
    if (f->state == FLOOD_WAITING && by_primary) {
      f->state = FLOOD_SETTLED;
      addOutcome(true, now_ms);
    }
    return;
  }

  f = slotFor(now_ms);
  memcpy(f->hash, hash, STANDBY_HASH_BYTES);
  f->t_ms = now_ms;
  if (by_primary) {
    f->state = FLOOD_SETTLED;
    addOutcome(true, now_ms);
  } else {
    f->state = FLOOD_WAITING;
  }
}

void StandbyWatch::expire(uint32_t now_ms) {
  uint32_t window_ms = (uint32_t)_window_s * 1000UL;
  uint32_t keep_ms = window_ms * STANDBY_DONE_KEEP_WINDOWS;
  for (int i = 0; i < STANDBY_PENDING; i++) {
    StandbyFlood* f = &_recent[i];
    if (f->state == FLOOD_WAITING && now_ms - f->t_ms >= window_ms) {
      f->state = FLOOD_SETTLED;
      addOutcome(false, now_ms);
    }
    if (f->state == FLOOD_SETTLED && now_ms - f->t_ms >= keep_ms) {
      f->state = FLOOD_EMPTY;
    }
  }
}

uint8_t StandbyWatch::onAdvert(const uint8_t* pub_key, bool direct, uint32_t timestamp, uint32_t clock_now,
                               uint32_t now_ms) {
  if (!isPrimaryKey(pub_key)) return STANDBY_ADVERT_IGNORED;
  if (!direct) return STANDBY_ADVERT_IGNORED;
  if (_advert_heard) {
    if (timestamp <= _advert_ts) return STANDBY_ADVERT_IGNORED;   // an old one again (replayed or a late copy)
  } else if (clock_now >= STANDBY_CLOCK_SET_MIN) {
    // The first since a start: with nothing to be newer than, it must at least be recent.
    uint32_t fresh_h = _advert_h;
    if (fresh_h == 0) {
      fresh_h = STANDBY_ADVERT_FRESH_H_DEF;
    }
    if (timestamp < clock_now && clock_now - timestamp > fresh_h * 3600UL) {
      return STANDBY_ADVERT_IGNORED;
    }
  }
  _advert_heard = true;
  _advert_ts = timestamp;
  _advert_ms = now_ms;
  if (!_pinned) {
    pinPrimary(pub_key);
    return STANDBY_ADVERT_PINNED;
  }
  return STANDBY_ADVERT_COUNTED;
}

void StandbyWatch::setMargin(bool has, float margin_db, uint32_t now_ms) {
  _has_margin = has;
  _margin = margin_db;
  bool low = has && margin_db < (float)_margin_db;
  if (!low) {
    _margin_low_since_ms = 0;
  } else if (_margin_low_since_ms == 0) {
    _margin_low_since_ms = now_ms ? now_ms : 1;
  }
}

// Of the last *count* outcomes (no more than are kept), how many were relayed.
int StandbyWatch::relayedInLast(int count) const {
  int relayed = 0;
  for (int k = 1; k <= count; k++) {
    int pos = (_ring_pos + STANDBY_RING_MAX - k) % STANDBY_RING_MAX;
    if (_ring[pos / 8] & (1 << (pos % 8))) {
      relayed++;
    }
  }
  return relayed;
}

float StandbyWatch::ratioNow() const {
  uint8_t count = _ring_len < _n ? _ring_len : _n;
  if (count == 0) return -1;
  return (float)relayedInLast(count) / (float)count;
}

double StandbyWatch::binomialTail(int k, int m, double p) {
  if (k < 0) return 0;
  if (k >= m) return 1;
  // Terms built one from the last, from P(0) = (1-p)^m: P(i+1) = P(i) * (m-i)/(i+1) * p/(1-p).
  double term = pow(1.0 - p, m);
  double sum = term;
  for (int i = 0; i < k; i++) {
    term *= (double)(m - i) / (double)(i + 1) * p / (1.0 - p);
    sum += term;
  }
  return sum;
}

// The relay ratio is failing when, over the last N, 2N, 4N ... outcomes (as many as are kept), so few
// were relayed that a primary still relaying at ratio x its baseline would do that badly less than
// STANDBY_FAIL_P of the time. So the primary is judged against half its baseline (at ratio 0.5), not the
// baseline itself: over many floods even a slow drift from the baseline (the mix of senders changes
// through the day) would look significant. Looking back further lets a low baseline still be judged.
bool StandbyWatch::ratioFailing() const {
  float base = ratioBase();
  if (_ring_len < _n || _base_heard < (float)_n || base <= 0) return false;
  double p = base * (double)_ratio_pct / 100.0;
  if (p < STANDBY_BASE_CLAMP) p = STANDBY_BASE_CLAMP;
  if (p > 1.0 - STANDBY_BASE_CLAMP) p = 1.0 - STANDBY_BASE_CLAMP;
  int m = _n;
  while (true) {
    int relayed = relayedInLast(m);
    if (binomialTail(relayed, m, p) < STANDBY_FAIL_P) {
      return true;
    }
    if (m >= _ring_len) break;
    m *= 2;
    if (m > _ring_len) {
      m = _ring_len;   // the last pass takes every outcome kept
    }
  }
  return false;
}

float StandbyWatch::ratioBase() const {
  if (_base_heard < 1.0f) return -1;
  return _base_relayed / _base_heard;   // aging scales both alike: the ratio needs no aging
}

long StandbyWatch::advertAgeS(uint32_t now_ms) const {
  if (!_advert_heard) return -1;
  return (long)((now_ms - _advert_ms) / 1000UL);
}

// The reason the primary counts as failing now, or 0.
uint8_t StandbyWatch::failing(uint32_t now_ms) const {
  // Relay ratio: needs N outcomes and a baseline of at least N floods in which the primary relayed some.
  if (ratioFailing()) {
    return STANDBY_WHY_RATIO;
  }
  if (_margin_low_since_ms != 0 && now_ms - _margin_low_since_ms >= STANDBY_MARGIN_HOLD_S * 1000UL) {
    return STANDBY_WHY_MARGIN;
  }
  if (_advert_h != 0 && _advert_heard && now_ms - _advert_ms >= (uint32_t)_advert_h * 3600000UL) {
    return STANDBY_WHY_ADVERT;
  }
  return 0;
}

void StandbyWatch::change(bool active, uint8_t why, uint32_t now_ms) {
  _active = active;
  _why = why;
  _since_ms = now_ms;
  _pending_takeover_ms = 0;
  _healthy_since_ms = 0;
  _floods_since_healthy = 0;
  if (_changes < 0xFFFF) {
    _changes++;
  }
}

uint32_t StandbyWatch::nextRandom() {
  // xorshift32: enough to spread several standbys' takeovers apart.
  _rng ^= _rng << 13;
  _rng ^= _rng >> 17;
  _rng ^= _rng << 5;
  return _rng;
}

void StandbyWatch::tick(uint32_t now_ms) {
  if (!_set) return;
  expire(now_ms);

  uint8_t why = failing(now_ms);

  if (!_active) {
    // In standby: take over once a failure has lasted through the random delay.
    if (why == 0) {
      _pending_takeover_ms = 0;
      return;
    }
    if (_pending_takeover_ms == 0) {
      uint32_t delay_ms = (nextRandom() % (STANDBY_TAKEOVER_JITTER_S * 1000UL + 1));
      _pending_takeover_ms = (now_ms + delay_ms) | 1;   // never 0
      _pending_why = why;
      return;
    }
    if ((int32_t)(now_ms - _pending_takeover_ms) >= 0) {
      change(true, _pending_why, now_ms);
    }
    return;
  }

  // Active: stand down once the primary has been healthy long enough. Healthy needs every signal
  // judged and good: N outcomes and a baseline, the advert heard when that check is on.
  float base = ratioBase();
  bool judged = _ring_len >= _n && _base_heard >= (float)_n && base > 0;
  if (_advert_h != 0 && !_advert_heard) {
    judged = false;
  }
  if (why != 0 || !judged) {
    _healthy_since_ms = 0;
    _floods_since_healthy = 0;
    return;
  }
  if (_healthy_since_ms == 0) {
    _healthy_since_ms = now_ms ? now_ms : 1;
    _floods_since_healthy = 0;
    return;
  }
  uint32_t recover_ms = (uint32_t)_recover_min * 60000UL;
  if (now_ms - _healthy_since_ms >= recover_ms && _floods_since_healthy >= 2UL * _n) {
    change(false, STANDBY_WHY_HEALTHY, now_ms);
  }
}

bool StandbyWatch::holds(bool unscoped) {
  if (active()) return false;
  if (_floods == STANDBY_FLOODS_UNSCOPED && !unscoped) return false;
  _held++;
  return true;
}

const char* StandbyWatch::reasonName(uint8_t why) {
  switch (why) {
    case STANDBY_WHY_START:
      return "start";
    case STANDBY_WHY_HEALTHY:
      return "healthy";
    case STANDBY_WHY_RATIO:
      return "ratio";
    case STANDBY_WHY_MARGIN:
      return "margin";
    case STANDBY_WHY_ADVERT:
      return "advert";
    default:
      return "?";
  }
}

float StandbyWatch::decodeLimit(uint8_t sf) {
  if (sf < 7) sf = 7;
  if (sf > 12) sf = 12;
  return -7.5f - 2.5f * (float)(sf - 7);
}
