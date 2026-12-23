#include "SourceFairness.h"

#include <string.h>

static const char HEX_DIGITS[] = "0123456789ABCDEF";

static char* putHex(char* out, const uint8_t* bytes, uint8_t len) {
  for (uint8_t i = 0; i < len; i++) {
    *out++ = HEX_DIGITS[bytes[i] >> 4];
    *out++ = HEX_DIGITS[bytes[i] & 0x0F];
  }
  return out;
}

void FairSource::clear() {
  memset(this, 0, sizeof(*this));
}

bool FairSource::sameAs(const FairSource& other) const {
  if (kind != other.kind || id_len != other.id_len || relay_len != other.relay_len) {
    return false;
  }
  if (memcmp(id, other.id, id_len) != 0) {
    return false;
  }
  return memcmp(relay, other.relay, relay_len) == 0;
}

static const char* kindLabel(uint8_t kind) {
  switch (kind) {
    case FAIR_KIND_KEY:
      return "Key";
    case FAIR_KIND_SENDER:
      return "Sndr";
    case FAIR_KIND_CHANNEL:
      return "Chan";
    case FAIR_KIND_TYPE:
      return "Type";
    default:
      return "?";
  }
}

void FairSource::format(char* buf) const {
  char* out = buf;
  const char* label = kindLabel(kind);
  while (*label) {
    *out++ = *label++;
  }
  *out++ = ':';
  out = putHex(out, id, id_len);
  if (relay_len > 0) {
    *out++ = '>';
    out = putHex(out, relay, relay_len);
  }
  *out = 0;
}

static uint32_t sumSlots(const uint16_t* slots) {
  uint32_t sum = 0;
  for (int i = 0; i < RESERVE_SLOTS; i++) {
    sum += slots[i];
  }
  return sum;
}

static uint32_t sumHourSlots(const uint16_t* slots) {
  uint32_t sum = 0;
  for (int i = 0; i < PERSIST_SLOTS; i++) {
    sum += slots[i];
  }
  return sum;
}

// Adds to a 16-bit slot without wrapping (a slot is 10 s, so this only guards against nonsense).
static void addSaturating(uint16_t* slot, uint32_t ms) {
  uint32_t sum = (uint32_t)*slot + ms;
  if (sum > 0xFFFF) {
    sum = 0xFFFF;
  }
  *slot = (uint16_t)sum;
}

// Adds airtime to an hour slot, in PERSIST_UNIT_MS rounded to the nearest unit. Any flood counts
// as at least one unit, so a slot with demand is never read as idle.
static void addHourUnits(uint16_t* slot, uint32_t ms) {
  uint32_t units = (ms + PERSIST_UNIT_MS / 2) / PERSIST_UNIT_MS;
  if (units == 0 && ms > 0) {
    units = 1;
  }
  addSaturating(slot, units);
}

void SourceFairness::clear() {
  memset(_entries, 0, sizeof(_entries));
  _open = 0;
  _started = false;
  _slot_start_ms = 0;
  memset(_hour_total, 0, sizeof(_hour_total));
  _hour_open = 0;
  _hour_slot_start_ms = 0;
}

void SourceFairness::update(uint32_t now_ms) {
  if (!_started) {
    _started = true;
    _slot_start_ms = now_ms;
    _hour_slot_start_ms = now_ms;
    return;
  }

  // The hour's 5-minute slots, in the same way as the minute's below.
  uint32_t hour_closed = 0;
  while ((uint32_t)(now_ms - _hour_slot_start_ms) >= PERSIST_SLOT_MS && hour_closed < PERSIST_SLOTS) {
    _hour_slot_start_ms += PERSIST_SLOT_MS;
    _hour_open = (uint8_t)((_hour_open + 1) % PERSIST_SLOTS);
    _hour_total[_hour_open] = 0;
    for (int i = 0; i < FAIR_SOURCES; i++) {
      _entries[i].hour_demand[_hour_open] = 0;
      _entries[i].hour_forwarded[_hour_open] = 0;
    }
    hour_closed++;
  }
  if ((uint32_t)(now_ms - _hour_slot_start_ms) >= PERSIST_SLOT_MS) {
    _hour_slot_start_ms = now_ms;   // a long gap: start the open slot now
  }

  // Close the slots that ended since the last call, as AirtimeReserve does.
  uint32_t closed = 0;
  while ((uint32_t)(now_ms - _slot_start_ms) >= RESERVE_SLOT_MS && closed < RESERVE_SLOTS) {
    _slot_start_ms += RESERVE_SLOT_MS;
    _open = (uint8_t)((_open + 1) % RESERVE_SLOTS);
    for (int i = 0; i < FAIR_SOURCES; i++) {
      _entries[i].demand[_open] = 0;
      _entries[i].forwarded[_open] = 0;
    }
    closed++;
  }
  if ((uint32_t)(now_ms - _slot_start_ms) >= RESERVE_SLOT_MS) {
    _slot_start_ms = now_ms;   // a long gap: start the open slot now
  }
}

int SourceFairness::find(const FairSource& source) const {
  for (int i = 0; i < FAIR_SOURCES; i++) {
    if (_entries[i].source.kind != FAIR_KIND_NONE && _entries[i].source.sameAs(source)) {
      return i;
    }
  }
  return -1;
}

// The source's entry, or a new one in place of the entry with the least demand over the hour (an
// unused or idle one first). A busy source is never the one replaced while a lighter one exists, and
// a steady sender keeps its hour across a quiet minute.
int SourceFairness::findOrAdd(const FairSource& source) {
  int index = find(source);
  if (index >= 0) {
    return index;
  }
  int lightest = 0;
  uint32_t lightest_demand = 0xFFFFFFFFUL;
  for (int i = 0; i < FAIR_SOURCES; i++) {
    uint32_t demand = 0;
    if (_entries[i].source.kind != FAIR_KIND_NONE) {
      // The hour in ms, plus the minute so that ties within one 10 ms unit still go by the minute.
      demand = sumHourSlots(_entries[i].hour_demand) * PERSIST_UNIT_MS + sumSlots(_entries[i].demand);
    }
    if (demand < lightest_demand) {
      lightest = i;
      lightest_demand = demand;
    }
    if (demand == 0) {
      break;
    }
  }
  memset(&_entries[lightest], 0, sizeof(Entry));
  _entries[lightest].source = source;
  return lightest;
}

bool SourceFairness::overLimit(const FairSource& source, uint32_t est_ms) const {
  uint32_t forwarded = 0;
  int index = find(source);
  if (index >= 0) {
    forwarded = forwardedAt(index);
  }
  return (uint64_t)forwarded + est_ms > shareFor(source);
}

void SourceFairness::record(const FairSource& source, uint32_t est_ms, bool forwarded) {
  _hour_total[_hour_open] += est_ms;   // every unscoped flood, whether its source is tracked or not
  int index = findOrAdd(source);
  addSaturating(&_entries[index].demand[_open], est_ms);
  addHourUnits(&_entries[index].hour_demand[_hour_open], est_ms);
  if (forwarded) {
    addSaturating(&_entries[index].forwarded[_open], est_ms);
    addHourUnits(&_entries[index].hour_forwarded[_hour_open], est_ms);
  }
}

bool SourceFairness::overHourShare(const FairSource& source, uint32_t est_ms) const {
  int index = find(source);
  if (index < 0 || !persistentAt(index)) {
    return false;
  }
  uint64_t after = (uint64_t)hourForwardedAt(index) + est_ms;
  return after * 100 > (uint64_t)hourTotal() * PERSIST_CAP_PCT;
}

uint32_t SourceFairness::hourTotal() const {
  uint32_t total = 0;
  for (int i = 0; i < PERSIST_SLOTS; i++) {
    total += _hour_total[i];
  }
  return total;
}

uint32_t SourceFairness::hourDemandAt(int index) const {
  if (_entries[index].source.kind == FAIR_KIND_NONE) {
    return 0;
  }
  return sumHourSlots(_entries[index].hour_demand) * PERSIST_UNIT_MS;
}

uint32_t SourceFairness::hourForwardedAt(int index) const {
  if (_entries[index].source.kind == FAIR_KIND_NONE) {
    return 0;
  }
  return sumHourSlots(_entries[index].hour_forwarded) * PERSIST_UNIT_MS;
}

int SourceFairness::hourActiveSlotsAt(int index) const {
  if (_entries[index].source.kind == FAIR_KIND_NONE) {
    return 0;
  }
  int active = 0;
  for (int i = 0; i < PERSIST_SLOTS; i++) {
    if (_entries[index].hour_demand[i] > 0) {
      active++;
    }
  }
  return active;
}

bool SourceFairness::persistentAt(int index) const {
  if (hourActiveSlotsAt(index) < PERSIST_MIN_SLOTS) {
    return false;
  }
  uint32_t total = hourTotal();
  if (total == 0) {
    return false;
  }
  return (uint64_t)hourDemandAt(index) * 100 >= (uint64_t)total * PERSIST_FLAG_PCT;
}

int SourceFairness::persistent(int rank) const {
  // Selection by repeated maximum, as in busiest().
  uint32_t above = 0xFFFFFFFFUL;
  int above_index = -1;
  int found = -1;
  for (int r = 0; r <= rank; r++) {
    found = -1;
    uint32_t best = 0;
    for (int i = 0; i < FAIR_SOURCES; i++) {
      if (!persistentAt(i)) {
        continue;
      }
      uint32_t demand = hourDemandAt(i);
      bool after_previous = demand < above || (demand == above && i > above_index);
      if (after_previous && (found < 0 || demand > best)) {
        found = i;
        best = demand;
      }
    }
    if (found < 0) {
      return -1;
    }
    above = best;
    above_index = found;
  }
  return found;
}

int SourceFairness::activeSources() const {
  int count = 0;
  for (int i = 0; i < FAIR_SOURCES; i++) {
    if (demandAt(i) > 0) {
      count++;
    }
  }
  return count;
}

uint32_t SourceFairness::totalDemand() const {
  uint32_t total = 0;
  for (int i = 0; i < FAIR_SOURCES; i++) {
    total += demandAt(i);
  }
  return total;
}

uint32_t SourceFairness::shareAt(int index) const {
  return shareFor(_entries[index].source);
}

// The limit for a source, tracked or not: FAIR_HEADROOM times the average demand of every other
// active source, at least FAIR_FLOOR_MS; no limit when there is no other.
uint32_t SourceFairness::shareFor(const FairSource& source) const {
  uint32_t own = 0;
  int index = find(source);
  if (index >= 0) {
    own = demandAt(index);
  }
  int others = activeSources();
  if (own > 0) {
    others--;
  }
  if (others <= 0) {
    return 0xFFFFFFFFUL;   // alone on the channel: nobody to be fair to
  }
  uint32_t others_average = (totalDemand() - own) / (uint32_t)others;
  uint32_t allowed = others_average * FAIR_HEADROOM;
  if (allowed < FAIR_FLOOR_MS) {
    allowed = FAIR_FLOOR_MS;
  }
  return allowed;
}

int SourceFairness::busiest(int rank) const {
  // Selection by repeated maximum: rank is small (the CLI asks for the top three).
  uint32_t above = 0xFFFFFFFFUL;   // demand of the previous rank
  int above_index = -1;
  int found = -1;
  for (int r = 0; r <= rank; r++) {
    found = -1;
    uint32_t best = 0;
    for (int i = 0; i < FAIR_SOURCES; i++) {
      uint32_t demand = demandAt(i);
      if (demand == 0) {
        continue;
      }
      // Below the previous rank, or equal to it but later in the table (ties keep table order).
      bool after_previous = demand < above || (demand == above && i > above_index);
      if (after_previous && (found < 0 || demand > best)) {
        found = i;
        best = demand;
      }
    }
    if (found < 0) {
      return -1;
    }
    above = best;
    above_index = found;
  }
  return found;
}

uint32_t SourceFairness::demandAt(int index) const {
  if (_entries[index].source.kind == FAIR_KIND_NONE) {
    return 0;
  }
  return sumSlots(_entries[index].demand);
}

uint32_t SourceFairness::forwardedAt(int index) const {
  if (_entries[index].source.kind == FAIR_KIND_NONE) {
    return 0;
  }
  return sumSlots(_entries[index].forwarded);
}
