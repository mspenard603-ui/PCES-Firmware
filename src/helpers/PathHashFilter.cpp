#include "PathHashFilter.h"

#include <stdio.h>

PathHashFilter::PathHashFilter() {
  _min_size = PATH_HASH_MIN_OFF;
  _dropped = 0;
}

bool PathHashFilter::setMin(uint8_t min_size) {
  if (min_size < PATH_HASH_MIN_OFF || min_size > PATH_HASH_MIN_MAX) {
    return false;
  }
  _min_size = min_size;
  return true;
}

uint8_t PathHashFilter::minSize() const {
  return _min_size;
}

bool PathHashFilter::isOn() const {
  return _min_size > PATH_HASH_MIN_OFF;
}

bool PathHashFilter::blocks(uint8_t hash_size) {
  if (hash_size >= _min_size) {
    return false;
  }
  _dropped++;
  return true;
}

uint32_t PathHashFilter::dropped() const {
  return _dropped;
}

void PathHashFilter::clearCounters() {
  _dropped = 0;
}

void PathHashFilter::format(char* out, size_t out_size) const {
  if (!isOn()) {
    snprintf(out, out_size, "> %u (off: every flood relayed)", (unsigned)_min_size);
    return;
  }
  if (_min_size == 2) {
    snprintf(out, out_size, "> 2 (1-byte floods not relayed) dropped=%lu", (unsigned long)_dropped);
    return;
  }
  snprintf(out, out_size, "> 3 (1- and 2-byte floods not relayed) dropped=%lu", (unsigned long)_dropped);
}
