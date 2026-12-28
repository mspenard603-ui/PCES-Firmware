#include "BridgeGuard.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static const double EARTH_RADIUS_KM = 6371.0;
static const double DEG_TO_RAD = 3.14159265358979323846 / 180.0;

BridgeGuard::BridgeGuard() {
  _home_set = false;
  _home_lat = 0;
  _home_lon = 0;
  _reach_km = BRIDGE_REACH_KM;
  _link_km = BRIDGE_LINK_KM;
  clear();
}

void BridgeGuard::clear() {
  memset(_far, 0, sizeof(_far));
  memset(_local, 0, sizeof(_local));
  _far_adverts = 0;
  _dropped = 0;
  _local_full_until = 0;
}

void BridgeGuard::setHome(double lat, double lon) {
  _home_set = !(lat == 0 && lon == 0);
  _home_lat = lat;
  _home_lon = lon;
}

void BridgeGuard::setLimits(uint16_t reach_km, uint16_t link_km) {
  _reach_km = reach_km;
  _link_km = link_km;
}

double BridgeGuard::distanceKm(double lat1, double lon1, double lat2, double lon2) {
  double la1 = lat1 * DEG_TO_RAD;
  double la2 = lat2 * DEG_TO_RAD;
  double dlat = la2 - la1;
  double dlon = (lon2 - lon1) * DEG_TO_RAD;
  double h = sin(dlat / 2) * sin(dlat / 2) + cos(la1) * cos(la2) * sin(dlon / 2) * sin(dlon / 2);
  if (h > 1) {
    h = 1;
  }
  return 2 * EARTH_RADIUS_KM * asin(sqrt(h));
}

double BridgeGuard::allowanceKm(uint8_t links) const {
  if (links < 1) {
    links = 1;
  }
  return (double)_reach_km + (double)(links - 1) * (double)_link_km;
}

// The time of the newest far advert through this hop; 0 for an empty slot.
static uint32_t newestSighting(const BridgeFarHop* e) {
  uint32_t newest = 0;
  for (int i = 0; i < BRIDGE_ORIGINS_TO_MARK; i++) {
    if (e->origin_t[i] > newest) {
      newest = e->origin_t[i];
    }
  }
  return newest;
}

static void startEntry(BridgeFarHop* e, const uint8_t* hop) {
  memset(e, 0, sizeof(*e));
  memcpy(e->hop, hop, BRIDGE_HOP_BYTES);
}

BridgeFarHop* BridgeGuard::farEntry(const uint8_t* hop, bool create, uint32_t now) {
  for (int i = 0; i < BRIDGE_FAR_HOPS; i++) {
    if (newestSighting(&_far[i]) != 0 && memcmp(_far[i].hop, hop, BRIDGE_HOP_BYTES) == 0) {
      return &_far[i];
    }
  }
  if (!create) {
    return NULL;
  }
  for (int i = 0; i < BRIDGE_FAR_HOPS; i++) {
    if (newestSighting(&_far[i]) == 0) {
      startEntry(&_far[i], hop);
      return &_far[i];
    }
  }
  // All in use: the one seen longest ago gives way, unless it is marked (marks are kept).
  BridgeFarHop* victim = NULL;
  for (int i = 0; i < BRIDGE_FAR_HOPS; i++) {
    BridgeFarHop* e = &_far[i];
    if (e->marked_until > now) {
      continue;
    }
    if (victim == NULL || newestSighting(e) < newestSighting(victim)) {
      victim = e;
    }
  }
  if (victim != NULL) {
    startEntry(victim, hop);
  }
  return victim;
}

BridgeLocalHop* BridgeGuard::localEntry(const uint8_t* hop, bool create, uint32_t now) {
  BridgeLocalHop* oldest = NULL;
  for (int i = 0; i < BRIDGE_LOCAL_HOPS; i++) {
    BridgeLocalHop* e = &_local[i];
    if (e->t != 0 && memcmp(e->hop, hop, BRIDGE_HOP_BYTES) == 0) {
      return e;
    }
    if (create && (oldest == NULL || e->t < oldest->t)) {
      oldest = e;
    }
  }
  if (oldest != NULL) {
    if (oldest->t != 0 && now - oldest->t < BRIDGE_HOLD_SECS) {
      // Forgetting a hop local adverts still use: until it would have lapsed, nothing is marked.
      uint32_t until = oldest->t + BRIDGE_HOLD_SECS;
      if (until > _local_full_until) {
        _local_full_until = until;
      }
    }
    memcpy(oldest->hop, hop, BRIDGE_HOP_BYTES);
    oldest->t = 0;
  }
  return oldest;
}

bool BridgeGuard::seenLocally(const uint8_t* hop, uint32_t now) const {
  for (int i = 0; i < BRIDGE_LOCAL_HOPS; i++) {
    const BridgeLocalHop* e = &_local[i];
    if (e->t != 0 && memcmp(e->hop, hop, BRIDGE_HOP_BYTES) == 0) {
      return now - e->t < BRIDGE_HOLD_SECS;
    }
  }
  return false;
}

void BridgeGuard::noteFar(const uint8_t* hop, const uint8_t* origin, uint32_t now) {
  BridgeFarHop* e = farEntry(hop, true, now);
  if (e == NULL) {
    return;   // every slot holds a marked hop
  }
  // The origin goes into its own slot if it has one, else into the older (or an empty) one.
  int slot = -1;
  for (int i = 0; i < BRIDGE_ORIGINS_TO_MARK; i++) {
    if (e->origin_t[i] != 0 && memcmp(e->origin[i], origin, BRIDGE_ORIGIN_BYTES) == 0) {
      slot = i;
    }
  }
  if (slot < 0) {
    slot = 0;
    for (int i = 1; i < BRIDGE_ORIGINS_TO_MARK; i++) {
      if (e->origin_t[i] < e->origin_t[slot]) {
        slot = i;
      }
    }
  }
  memcpy(e->origin[slot], origin, BRIDGE_ORIGIN_BYTES);
  e->origin_t[slot] = now;

  int recent = 0;
  for (int i = 0; i < BRIDGE_ORIGINS_TO_MARK; i++) {
    if (e->origin_t[i] != 0 && now - e->origin_t[i] < BRIDGE_HOLD_SECS) {
      recent++;
    }
  }
  if (recent >= BRIDGE_ORIGINS_TO_MARK && !seenLocally(hop, now) && !localFull(now)) {
    e->marked_until = now + BRIDGE_HOLD_SECS;
  }
}

void BridgeGuard::noteLocal(const uint8_t* hop, uint32_t now) {
  BridgeLocalHop* e = localEntry(hop, true, now);
  e->t = now;
  BridgeFarHop* far = farEntry(hop, false, now);
  if (far != NULL) {
    far->marked_until = 0;   // a hop local adverts use is never blocked
  }
}

bool BridgeGuard::onAdvert(const uint8_t* origin, bool has_pos, double lat, double lon,
                           const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now) {
  if (!_home_set || !has_pos || (lat == 0 && lon == 0)) {
    return false;   // nothing to judge by: an advert without a position is no evidence either way
  }
  uint8_t links = hop_count + 1;
  double km = distanceKm(_home_lat, _home_lon, lat, lon);
  bool far = km > allowanceKm(links);
  // Local evidence is an origin within one long link of here. One farther away that still fits the
  // allowance (a long path) says nothing about the hops it came through: it may be bridged too.
  bool local = km <= _reach_km;
  if (far) {
    _far_adverts++;
  }
  if (hash_size < BRIDGE_HOP_BYTES) {
    return far;   // 1-byte hops are shared by hundreds of nodes: nothing is learned from them
  }
  for (uint8_t i = 0; i < hop_count; i++) {
    const uint8_t* hop = &path[i * hash_size];
    if (far) {
      noteFar(hop, origin, now);
    } else if (local) {
      noteLocal(hop, now);
    }
  }
  return far;
}

bool BridgeGuard::blocks(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now) {
  if (!_home_set || hash_size < BRIDGE_HOP_BYTES) {
    return false;
  }
  for (uint8_t i = 0; i < hop_count; i++) {
    BridgeFarHop* e = farEntry(&path[i * hash_size], false, now);
    if (e != NULL && e->marked_until > now) {
      if (e->dropped < 0xFFFF) {
        e->dropped++;
      }
      _dropped++;
      return true;
    }
  }
  return false;
}

int BridgeGuard::markedCount(uint32_t now) const {
  int n = 0;
  for (int i = 0; i < BRIDGE_FAR_HOPS; i++) {
    if (_far[i].marked_until > now) {
      n++;
    }
  }
  return n;
}

int BridgeGuard::list(char* out, size_t room, uint32_t now) const {
  out[0] = 0;
  bool shown[BRIDGE_FAR_HOPS] = { false };
  size_t used = 0;
  int listed = 0;
  while (true) {
    // The marked hop with the newest far advert not listed yet.
    int pick = -1;
    uint32_t pick_t = 0;
    for (int i = 0; i < BRIDGE_FAR_HOPS; i++) {
      const BridgeFarHop* e = &_far[i];
      if (shown[i] || e->marked_until <= now) {
        continue;
      }
      uint32_t t = newestSighting(e);
      if (pick < 0 || t > pick_t) {
        pick = i;
        pick_t = t;
      }
    }
    if (pick < 0) {
      break;
    }
    shown[pick] = true;
    const BridgeFarHop* e = &_far[pick];
    int origins = 0;
    for (int k = 0; k < BRIDGE_ORIGINS_TO_MARK; k++) {
      if (e->origin_t[k] != 0 && now - e->origin_t[k] < BRIDGE_HOLD_SECS) {
        origins++;
      }
    }
    char line[40];
    unsigned hours = (unsigned)((now - pick_t) / 3600);
    snprintf(line, sizeof(line), "%s%02X%02X o=%d d=%u %uh", listed ? "\n" : "", e->hop[0], e->hop[1],
             origins, (unsigned)e->dropped, hours);
    size_t len = strlen(line);
    if (used + len + 1 > room) {
      break;
    }
    memcpy(&out[used], line, len + 1);
    used += len;
    listed++;
  }
  return listed;
}
