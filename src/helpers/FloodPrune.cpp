#include "FloodPrune.h"

#include <stdio.h>
#include <string.h>

static const uint32_t SECONDS_PER_HOUR = 3600;
static const uint16_t COUNT_MAX = 0xFFFF;

FloodPrune::FloodPrune() {
  _n = 0;
  _mode = GUARD_OFF;
  _expire_h = PRUNE_EXPIRE_H_DEF;
  _set_at = 0;
  _matched = 0;
  _dropped = 0;
  _queued = 0;
  _purged = 0;
}

bool FloodPrune::setExpireHours(uint16_t hours) {
  if (hours > PRUNE_EXPIRE_H_MAX) {
    return false;
  }
  _expire_h = hours;
  return true;
}

// A hex digit's value, or -1.
static int hexValue(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

int FloodPrune::setList(const char* text, uint32_t now) {
  PruneHop parsed[PRUNE_MAX_HOPS];
  int n = 0;
  bool empty = text[0] == 0 || strcmp(text, "none") == 0;

  const char* p = text;
  while (!empty) {
    // One hash: an even number of hex digits, 4 or 6 of them, up to a comma or the end.
    int digits = 0;
    uint8_t bytes[PRUNE_HOP_MAX_BYTES];
    while (*p != ',' && *p != 0) {
      int value = hexValue(*p);
      if (value < 0 || digits >= 2 * PRUNE_HOP_MAX_BYTES) {
        return PRUNE_SET_BAD_LIST;
      }
      if (digits % 2 == 0) {
        bytes[digits / 2] = (uint8_t)(value << 4);
      } else {
        bytes[digits / 2] |= (uint8_t)value;
      }
      digits++;
      p++;
    }
    if (digits % 2 != 0 || digits / 2 < PRUNE_HOP_MIN_BYTES) {
      return PRUNE_SET_BAD_LIST;
    }
    if (n >= PRUNE_MAX_HOPS) {
      return PRUNE_SET_BAD_LIST;
    }
    memcpy(parsed[n].hop, bytes, digits / 2);
    parsed[n].len = (uint8_t)(digits / 2);
    parsed[n].matched = 0;
    n++;
    if (*p == 0) {
      break;
    }
    p++;   // past the comma
  }

  bool clock_set = now >= PRUNE_CLOCK_SET;
  if (n > 0 && _expire_h > 0 && !clock_set) {
    return PRUNE_SET_NO_CLOCK;
  }
  memcpy(_hops, parsed, sizeof(PruneHop) * n);
  _n = (uint8_t)n;
  if (clock_set) {
    _set_at = now;
  } else {
    _set_at = 0;
  }
  return PRUNE_SET_OK;
}

PruneState FloodPrune::state(uint32_t now) const {
  if (_mode == GUARD_OFF) {
    return PRUNE_MODE_OFF;
  }
  if (_n == 0) {
    return PRUNE_NO_HOPS;
  }
  if (_expire_h == 0) {
    return PRUNE_ACTIVE;
  }
  if (now < PRUNE_CLOCK_SET) {
    return PRUNE_CLOCK_NOT_SET;
  }
  if (_set_at == 0 || now < _set_at) {
    return PRUNE_EXPIRED;   // set without a clock, or the clock went back: can't tell its age
  }
  if (now - _set_at >= (uint32_t)_expire_h * SECONDS_PER_HOUR) {
    return PRUNE_EXPIRED;
  }
  return PRUNE_ACTIVE;
}

uint32_t FloodPrune::secondsLeft(uint32_t now) const {
  if (_expire_h == 0 || _set_at == 0 || now < _set_at) {
    return 0;
  }
  uint32_t lifetime = (uint32_t)_expire_h * SECONDS_PER_HOUR;
  uint32_t age = now - _set_at;
  if (age >= lifetime) {
    return 0;
  }
  return lifetime - age;
}

PruneHop* FloodPrune::match(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now) {
  if (hop_count == 0 || state(now) != PRUNE_ACTIVE) {
    return NULL;
  }
  const uint8_t* last_hop = &path[(hop_count - 1) * hash_size];
  for (int i = 0; i < _n; i++) {
    PruneHop& entry = _hops[i];
    if (hash_size < entry.len || memcmp(last_hop, entry.hop, entry.len) != 0) {
      continue;
    }
    if (entry.matched < COUNT_MAX) {
      entry.matched++;
    }
    return &entry;
  }
  return NULL;
}

bool FloodPrune::blocks(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now) {
  if (match(path, hop_count, hash_size, now) == NULL) {
    return false;
  }
  _matched++;
  if (_mode != GUARD_ON) {
    return false;
  }
  _dropped++;
  return true;
}

bool FloodPrune::purges(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now) {
  if (match(path, hop_count, hash_size, now) == NULL) {
    return false;
  }
  _queued++;
  if (_mode != GUARD_ON) {
    return false;
  }
  _purged++;
  return true;
}

bool FloodPrune::isOwnRelay(bool is_flood, const uint8_t* path, uint8_t hop_count, uint8_t hash_size,
                            const uint8_t* self_hash) {
  if (!is_flood || hop_count == 0 || hash_size == 0) {
    return false;
  }
  const uint8_t* last_hop = &path[(hop_count - 1) * hash_size];
  return memcmp(last_hop, self_hash, hash_size) == 0;
}

bool FloodPrune::sameFlood(uint8_t type_a, const uint8_t* payload_a, int len_a,
                           uint8_t type_b, const uint8_t* payload_b, int len_b) {
  if (type_a != type_b || len_a != len_b) {
    return false;
  }
  return memcmp(payload_a, payload_b, len_a) == 0;
}

void FloodPrune::clearCounts() {
  _matched = 0;
  _dropped = 0;
  _queued = 0;
  _purged = 0;
  for (int i = 0; i < _n; i++) {
    _hops[i].matched = 0;
  }
}

// One hop as upper-case hex.
static int formatHop(char* out, const PruneHop& entry) {
  int pos = 0;
  for (int i = 0; i < entry.len; i++) {
    pos += sprintf(&out[pos], "%02X", entry.hop[i]);
  }
  return pos;
}

void FloodPrune::formatList(char* out, size_t room) const {
  if (room == 0) {
    return;
  }
  out[0] = 0;
  if (_n == 0) {
    if (room > 4) {
      strcpy(out, "none");
    }
    return;
  }
  size_t pos = 0;
  for (int i = 0; i < _n; i++) {
    char item[2 * PRUNE_HOP_MAX_BYTES + 2];
    int len = 0;
    if (i > 0) {
      item[len++] = ',';
    }
    len += formatHop(&item[len], _hops[i]);
    if (pos + len >= room) {
      break;
    }
    memcpy(&out[pos], item, len);
    pos += len;
    out[pos] = 0;
  }
}

void FloodPrune::formatCounts(char* out, size_t room) const {
  if (room == 0) {
    return;
  }
  out[0] = 0;
  // The hops with matches, most first: a selection over at most PRUNE_MAX_HOPS entries.
  bool listed[PRUNE_MAX_HOPS];
  memset(listed, 0, sizeof(listed));
  size_t pos = 0;
  bool first = true;
  while (true) {
    int best = -1;
    for (int i = 0; i < _n; i++) {
      if (listed[i] || _hops[i].matched == 0) {
        continue;
      }
      if (best < 0 || _hops[i].matched > _hops[best].matched) {
        best = i;
      }
    }
    if (best < 0) {
      return;
    }
    listed[best] = true;
    char item[24];
    int len = 0;
    if (!first) {
      len += sprintf(&item[len], ", ");
    }
    len += formatHop(&item[len], _hops[best]);
    len += sprintf(&item[len], " %u", (unsigned)_hops[best].matched);
    if (pos + len >= room) {
      return;
    }
    memcpy(&out[pos], item, len + 1);
    pos += len;
    first = false;
  }
}

size_t FloodPrune::save(uint8_t* out, size_t room) const {
  size_t needed = PRUNE_SAVED_HEADER + _n * (1 + PRUNE_HOP_MAX_BYTES);
  if (room < needed) {
    return 0;
  }
  out[0] = (uint8_t)_mode;
  out[1] = _expire_h & 0xFF;
  out[2] = _expire_h >> 8;
  out[3] = _set_at & 0xFF;
  out[4] = (_set_at >> 8) & 0xFF;
  out[5] = (_set_at >> 16) & 0xFF;
  out[6] = (_set_at >> 24) & 0xFF;
  out[7] = _n;
  size_t pos = PRUNE_SAVED_HEADER;
  for (int i = 0; i < _n; i++) {
    out[pos++] = _hops[i].len;
    memset(&out[pos], 0, PRUNE_HOP_MAX_BYTES);
    memcpy(&out[pos], _hops[i].hop, _hops[i].len);
    pos += PRUNE_HOP_MAX_BYTES;
  }
  return pos;
}

bool FloodPrune::restore(const uint8_t* data, size_t len) {
  FloodPrune fresh;
  *this = fresh;
  if (len < PRUNE_SAVED_HEADER) {
    return false;
  }
  uint8_t mode = data[0];
  uint16_t expire_h = data[1] | (data[2] << 8);
  uint32_t set_at = (uint32_t)data[3] | ((uint32_t)data[4] << 8) | ((uint32_t)data[5] << 16) | ((uint32_t)data[6] << 24);
  uint8_t n = data[7];
  bool mode_ok = mode == GUARD_OFF || mode == GUARD_COUNT || mode == GUARD_ON;
  if (!mode_ok || expire_h > PRUNE_EXPIRE_H_MAX || n > PRUNE_MAX_HOPS) {
    return false;
  }
  if (len < PRUNE_SAVED_HEADER + n * (size_t)(1 + PRUNE_HOP_MAX_BYTES)) {
    return false;
  }
  size_t pos = PRUNE_SAVED_HEADER;
  for (int i = 0; i < n; i++) {
    uint8_t hop_len = data[pos];
    if (hop_len < PRUNE_HOP_MIN_BYTES || hop_len > PRUNE_HOP_MAX_BYTES) {
      *this = fresh;
      return false;
    }
    _hops[i].len = hop_len;
    memcpy(_hops[i].hop, &data[pos + 1], PRUNE_HOP_MAX_BYTES);
    _hops[i].matched = 0;
    pos += 1 + PRUNE_HOP_MAX_BYTES;
  }
  _n = n;
  _mode = (GuardMode)mode;
  _expire_h = expire_h;
  _set_at = set_at;
  return true;
}
