// Host test for src/helpers/BridgeGuard (docs/pces/bridge-guard_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tb test/pces/test_bridgeguard.cpp src/helpers/BridgeGuard.cpp && /tmp/tb
#include "BridgeGuard.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// Positions from the 2026-12-26/27 event: NH-STRATHAMHILL (home), KN4EHC DeLand Airport (Florida),
// a Seacoast neighbor, a node near Manchester.
static const double HOME_LAT = 43.040, HOME_LON = -70.890;
static const double FL_LAT = 29.064, FL_LON = -81.288;
static const double LOCAL_LAT = 43.010, LOCAL_LON = -71.100;
static const double MANCH_LAT = 42.995, MANCH_LON = -71.455;

static const uint8_t ORIGIN_A[4] = {0x0A, 0x83, 0x7B, 0xB5};
static const uint8_t ORIGIN_B[4] = {0xE6, 0x43, 0xF4, 0xD9};
static const uint8_t ORIGIN_LOCAL[4] = {0xC6, 0x06, 0x12, 0x34};

// A path of 2-byte hops: Florida relays, then FBC9 (the hop next to home).
static const uint8_t BRIDGED_PATH[] = {0xD1, 0x0F, 0x6B, 0x03, 0xFB, 0xC9};
static const uint8_t LOCAL_PATH[] = {0xC6, 0x06, 0xFB, 0xC9};
static const uint8_t OTHER_PATH[] = {0xC6, 0x06, 0x2F, 0x2B};

int main() {
  BridgeGuard g;
  uint32_t t = 1800000000;

  // No home position: inactive, nothing is far and nothing is blocked.
  CHECK(!g.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t));
  CHECK(!g.blocks(BRIDGED_PATH, 3, 2, t));
  g.setHome(0, 0);
  CHECK(!g.hasHome());
  g.setHome(HOME_LAT, HOME_LON);
  CHECK(g.hasHome());

  // The allowance: one long link, then link_km each.
  CHECK(g.allowanceKm(1) == 400);
  CHECK(g.allowanceKm(6) == 400 + 5 * 150);
  double fl_km = BridgeGuard::distanceKm(HOME_LAT, HOME_LON, FL_LAT, FL_LON);
  CHECK(fl_km > 1750 && fl_km < 1900);
  CHECK(fabs(BridgeGuard::distanceKm(HOME_LAT, HOME_LON, MANCH_LAT, MANCH_LON) - 46) < 3);

  // Rule 1: a Florida advert after 3 hops (4 links, allowance 850 km) is far; a local one is not.
  CHECK(g.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t));
  CHECK(g.farAdverts() == 1);
  CHECK(!g.onAdvert(ORIGIN_LOCAL, true, LOCAL_LAT, LOCAL_LON, OTHER_PATH, 2, 2, t));
  // An advert without a position is no evidence either way.
  CHECK(!g.onAdvert(ORIGIN_B, false, 0, 0, BRIDGED_PATH, 3, 2, t));
  // Far enough only with many links: 1,800 km after 11 hops (allowance 2,200 km) passes.
  CHECK(!g.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, BRIDGED_PATH, 11, 2, t));

  // Rule 2: one far origin marks nothing; the same origin again neither.
  CHECK(g.markedCount(t) == 0);
  CHECK(g.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + 60));
  CHECK(g.markedCount(t + 60) == 0);
  CHECK(!g.blocks(BRIDGED_PATH, 3, 2, t + 60));
  // A second origin within a day marks the three hops it came through.
  CHECK(g.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + 3600));
  CHECK(g.markedCount(t + 3600) == 3);
  // Any flood through a marked hop is blocked (chat carries no position); others are not.
  const uint8_t chat_path[] = {0x6B, 0x03, 0xFB, 0xC9};
  CHECK(g.blocks(chat_path, 2, 2, t + 3700));
  CHECK(!g.blocks(OTHER_PATH, 2, 2, t + 3700));
  // A 3-byte path: compared by its first 2 bytes.
  const uint8_t chat_path3[] = {0xFB, 0xC9, 0x42};
  CHECK(g.blocks(chat_path3, 1, 3, t + 3700));
  // 1-byte paths: never blocked, and far adverts over them teach nothing.
  CHECK(!g.blocks(chat_path, 4, 1, t + 3700));
  CHECK(g.dropped() == 2);

  char out[160];
  CHECK(g.list(out, sizeof(out), t + 3700) == 3);
  CHECK(strstr(out, "FBC9 o=2 d=1 0h") != NULL);   // a flood counts for the first marked hop in its path
  CHECK(strstr(out, "6B03 o=2 d=1 0h") != NULL);

  // A local advert through FBC9 unmarks it at once (a local node uses it); the Florida hops stay.
  CHECK(!g.onAdvert(ORIGIN_LOCAL, true, LOCAL_LAT, LOCAL_LON, LOCAL_PATH, 2, 2, t + 4000));
  CHECK(!g.blocks(chat_path3, 1, 3, t + 4000));
  CHECK(g.blocks(chat_path, 2, 2, t + 4000));     // through 6B03
  CHECK(g.markedCount(t + 4000) == 2);
  // ... and while local adverts keep using it, far ones don't mark it again.
  CHECK(g.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + 5000));
  CHECK(g.markedCount(t + 5000) == 2);

  // Marks lapse a day after the last far advert.
  CHECK(g.markedCount(t + 5000 + BRIDGE_HOLD_SECS) == 0);
  CHECK(!g.blocks(chat_path, 2, 2, t + 5000 + BRIDGE_HOLD_SECS));

  // Origins a day apart don't add up.
  BridgeGuard g2;
  g2.setHome(HOME_LAT, HOME_LON);
  CHECK(g2.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t));
  CHECK(g2.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + BRIDGE_HOLD_SECS + 1));
  CHECK(g2.markedCount(t + BRIDGE_HOLD_SECS + 1) == 0);

  // Limits: a tighter link_km makes the 11-hop advert far.
  g2.setLimits(400, 100);
  CHECK(g2.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, BRIDGED_PATH, 11, 2, t));

  // A full table: marked hops are kept, the oldest unmarked one gives way.
  BridgeGuard g3;
  g3.setHome(HOME_LAT, HOME_LON);
  uint8_t path[2];
  for (int i = 0; i < BRIDGE_FAR_HOPS + 10; i++) {
    path[0] = 0x10;
    path[1] = (uint8_t)i;
    g3.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, path, 1, 2, t + i);
  }
  CHECK(g3.markedCount(t + 100) == 0);
  g3.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, path, 1, 2, t + 200);   // the newest hop: marked
  CHECK(g3.markedCount(t + 200) == 1);
  for (int i = 0; i < 2 * BRIDGE_FAR_HOPS; i++) {
    uint8_t other[2] = {0x20, (uint8_t)i};
    g3.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, other, 1, 2, t + 300 + i);
  }
  CHECK(g3.blocks(path, 1, 2, t + 400));

  // A full local table: forgetting a hop seen within the day stops new marks until it would have
  // lapsed (it might be a local hop that far adverts also came through); a day later marking resumes.
  BridgeGuard g4;
  g4.setHome(HOME_LAT, HOME_LON);
  for (int i = 0; i < BRIDGE_LOCAL_HOPS; i++) {
    uint8_t hop[2] = {(uint8_t)(0x30 + i / 256), (uint8_t)i};
    g4.onAdvert(ORIGIN_LOCAL, true, LOCAL_LAT, LOCAL_LON, hop, 1, 2, t + i);
  }
  CHECK(!g4.localFull(t + 1000));
  uint8_t one_more[2] = {0x7E, 0x01};
  g4.onAdvert(ORIGIN_LOCAL, true, LOCAL_LAT, LOCAL_LON, one_more, 1, 2, t + 1000);
  CHECK(g4.localFull(t + 1000));
  g4.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + 1100);
  g4.onAdvert(ORIGIN_B, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + 1200);
  CHECK(g4.markedCount(t + 1200) == 0);
  CHECK(!g4.blocks(BRIDGED_PATH, 3, 2, t + 1200));
  CHECK(!g4.localFull(t + BRIDGE_HOLD_SECS));   // the forgotten hop (seen at t) would have lapsed
  g4.onAdvert(ORIGIN_A, true, FL_LAT, FL_LON, BRIDGED_PATH, 3, 2, t + BRIDGE_HOLD_SECS + 10);
  CHECK(g4.markedCount(t + BRIDGE_HOLD_SECS + 10) == 3);

  g.clear();
  CHECK(g.farAdverts() == 0 && g.dropped() == 0 && g.markedCount(t) == 0);
  CHECK(g.hasHome());

  if (fails == 0) printf("all passed\n");
  return fails ? 1 : 0;
}
