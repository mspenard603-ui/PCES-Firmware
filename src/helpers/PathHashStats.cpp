#include "PathHashStats.h"

#include <stdio.h>
#include <string.h>

static const uint32_t MS_PER_HOUR = 3600000UL;

PathHashStats::PathHashStats() {
  clear(0);
}

void PathHashStats::clear(uint32_t now_ms) {
  memset(_by_size, 0, sizeof(_by_size));
  _since_ms = now_ms;
}

const PathHashStats::Counts* PathHashStats::countsFor(uint8_t hash_size) const {
  if (hash_size < 1 || hash_size > PATH_HASH_SIZES) {
    return NULL;
  }
  return &_by_size[hash_size - 1];
}

void PathHashStats::record(uint8_t hash_size, bool is_new, bool is_advert, uint32_t airtime_ms) {
  if (hash_size < 1 || hash_size > PATH_HASH_SIZES) {
    return;
  }
  Counts& c = _by_size[hash_size - 1];
  if (is_new) {
    c.new_floods++;
    if (is_advert) {
      c.adverts++;
    }
  } else {
    c.copies++;
  }
  c.airtime_ms += airtime_ms;
}

uint32_t PathHashStats::newFloods(uint8_t hash_size) const {
  const Counts* c = countsFor(hash_size);
  return c != NULL ? c->new_floods : 0;
}

uint32_t PathHashStats::copies(uint8_t hash_size) const {
  const Counts* c = countsFor(hash_size);
  return c != NULL ? c->copies : 0;
}

uint32_t PathHashStats::adverts(uint8_t hash_size) const {
  const Counts* c = countsFor(hash_size);
  return c != NULL ? c->adverts : 0;
}

uint32_t PathHashStats::airtimeMs(uint8_t hash_size) const {
  const Counts* c = countsFor(hash_size);
  return c != NULL ? c->airtime_ms : 0;
}

static int percentOf(uint64_t part, uint64_t whole) {
  if (whole == 0) {
    return -1;
  }
  return (int)((part * 100 + whole / 2) / whole);
}

int PathHashStats::newSharePct(uint8_t hash_size) const {
  uint64_t total = 0;
  for (int i = 0; i < PATH_HASH_SIZES; i++) {
    total += _by_size[i].new_floods;
  }
  return percentOf(newFloods(hash_size), total);
}

int PathHashStats::airtimeSharePct(uint8_t hash_size) const {
  uint64_t total = 0;
  for (int i = 0; i < PATH_HASH_SIZES; i++) {
    total += _by_size[i].airtime_ms;
  }
  return percentOf(airtimeMs(hash_size), total);
}

void PathHashStats::format(char* out, size_t out_size, uint32_t now_ms) const {
  const uint8_t ONE_BYTE = 1;
  unsigned hours = (unsigned)((now_ms - _since_ms) / MS_PER_HOUR);
  int new_share = newSharePct(ONE_BYTE);
  int air_share = airtimeSharePct(ONE_BYTE);
  if (new_share < 0) {
    snprintf(out, out_size, "> no floods heard yet; %uh", hours);
    return;
  }
  snprintf(out, out_size,
           "> new 1B=%lu 2B=%lu 3B=%lu (1B %d%%); copies 1B=%lu 2B=%lu 3B=%lu; adverts 1B=%lu 2B=%lu 3B=%lu; air 1B %d%%; %uh",
           (unsigned long)newFloods(1), (unsigned long)newFloods(2), (unsigned long)newFloods(3), new_share,
           (unsigned long)copies(1), (unsigned long)copies(2), (unsigned long)copies(3),
           (unsigned long)adverts(1), (unsigned long)adverts(2), (unsigned long)adverts(3), air_share, hours);
}
