#pragma once

// Bridge guard: floods bridged in from far away (an Internet bridge that hears packets in one place
// and transmits them in another) are not relayed. Off by default (pces.bridge).
//
// Rule 1: a flood advert carries its origin's position and the hops it travelled. One that came
// farther than reach_km + (links - 1) * link_km is "far" and is not relayed.
// Rule 2: the hops (2 bytes or more) that far adverts came through are learned. A hop is marked once
// far adverts from two different origins came through it within a day, and no local advert (one
// whose origin is within reach_km of here) did. A flood whose path has a marked hop is not relayed. A local advert
// through a hop unmarks it at once. Marks lapse a day after the last far advert through the hop.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_bridgeguard.cpp).
// Proposal and the data behind the numbers: docs/pces/bridge-guard_protocol_spec.md.

#include <stdint.h>
#include <stddef.h>

#ifndef BRIDGE_FAR_HOPS
  #define BRIDGE_FAR_HOPS    32    // hops far adverts came through
#endif
#ifndef BRIDGE_LOCAL_HOPS
  // Hops local adverts came through. A station in Manchester NH heard up to 215 distinct ones in a day
  // (2026-12-27); the table is full when it would have to forget one seen within the day.
  #define BRIDGE_LOCAL_HOPS  384
#endif

#define BRIDGE_HOP_BYTES        2        // hops are kept (and compared) by their first 2 bytes
#define BRIDGE_ORIGIN_BYTES     4        // a far advert's origin: its key prefix
#define BRIDGE_ORIGINS_TO_MARK  2        // distinct far origins through a hop before it is marked
#define BRIDGE_HOLD_SECS        86400UL  // how long far and local sightings count, and a mark lasts
#define BRIDGE_REACH_KM         400      // defaults: one long link ...
#define BRIDGE_LINK_KM          150      // ... and each further link
#define BRIDGE_KM_MAX           5000     // the most either setting accepts

struct BridgeFarHop {
  uint8_t  hop[BRIDGE_HOP_BYTES];
  uint8_t  origin[BRIDGE_ORIGINS_TO_MARK][BRIDGE_ORIGIN_BYTES];
  uint32_t origin_t[BRIDGE_ORIGINS_TO_MARK];   // 0: slot empty
  uint32_t marked_until;                       // 0: not marked
  uint16_t dropped;                            // floods not relayed for this hop, saturating
};

struct BridgeLocalHop {
  uint8_t  hop[BRIDGE_HOP_BYTES];
  uint32_t t;                                  // 0: slot empty
};

class BridgeGuard {
  BridgeFarHop _far[BRIDGE_FAR_HOPS];
  BridgeLocalHop _local[BRIDGE_LOCAL_HOPS];
  bool _home_set;
  double _home_lat, _home_lon;
  uint16_t _reach_km, _link_km;
  uint32_t _far_adverts, _dropped;
  uint32_t _local_full_until;   // no new marks before this: a local hop seen within the day was forgotten

  BridgeFarHop* farEntry(const uint8_t* hop, bool create, uint32_t now);
  BridgeLocalHop* localEntry(const uint8_t* hop, bool create, uint32_t now);
  bool seenLocally(const uint8_t* hop, uint32_t now) const;
  void noteFar(const uint8_t* hop, const uint8_t* origin, uint32_t now);
  void noteLocal(const uint8_t* hop, uint32_t now);

public:
  BridgeGuard();
  void clear();             // forgets every hop and the counts; keeps the settings and the home

  // This repeater's position, degrees. 0,0 (not set) leaves the guard inactive.
  void setHome(double lat, double lon);
  bool hasHome() const { return _home_set; }
  void setLimits(uint16_t reach_km, uint16_t link_km);
  uint16_t reachKm() const { return _reach_km; }
  uint16_t linkKm() const { return _link_km; }

  // The great-circle distance between two positions, km.
  static double distanceKm(double lat1, double lon1, double lat2, double lon2);
  // The farthest an advert can have come in this many links (hops travelled + 1).
  double allowanceKm(uint8_t links) const;

  // A flood advert with a verified signature. *origin*: its public key (first 4 bytes used);
  // *has_pos*, *lat*, *lon*: its advertised position, degrees; *path*: its path as received,
  // *hop_count* hops of *hash_size* bytes. Learns from it. -> true when it is far (not to be relayed).
  bool onAdvert(const uint8_t* origin, bool has_pos, double lat, double lon,
                const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now);

  // A flood about to be relayed. -> true when its path has a marked hop (not to be relayed).
  bool blocks(const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now);

  uint32_t farAdverts() const { return _far_adverts; }
  uint32_t dropped() const { return _dropped; }
  int markedCount(uint32_t now) const;
  // True while the local table has had to forget a hop seen within the day. No hop is marked then
  // (it might be one local adverts use); marks made before stay.
  bool localFull(uint32_t now) const { return now < _local_full_until; }

  // The marked hops, one "HHHH o=N d=N 3h" line each (origins, floods dropped, age of the last
  // far advert), newest first, at most *room* - 1 characters. -> the number listed.
  int list(char* out, size_t room, uint32_t now) const;
};
