// Host test for src/helpers/StandbyWatch (docs/pces/standby_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/ts test/pces/test_standby.cpp src/helpers/StandbyWatch.cpp && /tmp/ts
#include "StandbyWatch.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint8_t PRIMARY[4] = {0xF7, 0xC3, 0xA1, 0xB2};
static const uint8_t OTHER_HOP[2] = {0x6E, 0x01};     // a repeater that is not the primary
static const uint8_t FAKE_HOP[2] = {0xF7, 0x99};      // shares the primary's first byte only

// Full public keys: the primary's, and an impostor's ground to the same 4-byte prefix.
static uint8_t PRIMARY_KEY[STANDBY_FULL_KEY_BYTES];
static uint8_t IMPOSTOR_KEY[STANDBY_FULL_KEY_BYTES];
static const uint32_t CLOCK_NOW = 1767000000UL;   // late 2025: a set clock
static const uint32_t CLOCK_UNSET = 1715000000UL; // 2024: MeshCore's start date

static void makeKeys() {
  for (int i = 0; i < STANDBY_FULL_KEY_BYTES; i++) {
    PRIMARY_KEY[i] = (uint8_t)(0x10 + i);
    IMPOSTOR_KEY[i] = (uint8_t)(0x80 + i);
  }
  memcpy(PRIMARY_KEY, PRIMARY, sizeof(PRIMARY));
  memcpy(IMPOSTOR_KEY, PRIMARY, sizeof(PRIMARY));
}

// A directly heard advert from the primary, with our clock set to CLOCK_NOW.
static uint8_t advertFromPrimary(StandbyWatch& w, uint32_t timestamp, uint32_t t) {
  return w.onAdvert(PRIMARY_KEY, true, timestamp, CLOCK_NOW, t);
}

static const uint32_t SECOND = 1000;
static const uint32_t MINUTE = 60 * SECOND;
static const uint32_t HOUR = 60 * MINUTE;

static uint32_t packet_counter = 0;

static void nextHash(uint8_t* hash) {
  packet_counter++;
  memset(hash, 0, STANDBY_HASH_BYTES);
  memcpy(hash, &packet_counter, sizeof(packet_counter));
}

// One flood heard first from another repeater (2-byte hashes) and, when relayed is true, its
// copy from the primary a second later. The watch ticks every second through the flood's window.
static void flood(StandbyWatch& w, uint32_t& t, bool relayed) {
  uint8_t hash[STANDBY_HASH_BYTES];
  nextHash(hash);
  uint8_t first[2];
  memcpy(first, OTHER_HOP, 2);
  w.onFlood(hash, first, 1, 2, t);
  t += SECOND;
  w.tick(t);
  if (relayed) {
    uint8_t second[4] = {OTHER_HOP[0], OTHER_HOP[1], PRIMARY[0], PRIMARY[1]};
    w.onFlood(hash, second, 2, 2, t);
  }
  for (int i = 0; i < 9; i++) {
    t += SECOND;
    w.tick(t);
  }
}

// Floods, one every 10 s, for the given time, relayed with the given share (every k-th missed).
static void traffic(StandbyWatch& w, uint32_t& t, uint32_t duration_ms, int miss_every) {
  uint32_t end = t + duration_ms;
  int k = 0;
  while ((int32_t)(end - t) > 0) {
    k++;
    bool relayed = miss_every == 0 || (k % miss_every) != 0;
    flood(w, t, relayed);
  }
}

static void idle(StandbyWatch& w, uint32_t& t, uint32_t duration_ms) {
  uint32_t end = t + duration_ms;
  while ((int32_t)(end - t) > 0) {
    t += 10 * SECOND;
    w.tick(t);
  }
}

static void testOffDoesNothing() {
  StandbyWatch w;
  uint32_t t = 1000;
  CHECK(!w.isSet());
  CHECK(w.active());
  traffic(w, t, 10 * MINUTE, 0);
  CHECK(!w.holds(true));
  CHECK(w.relayed() == 0);
}

static void testStartsActiveThenStandsDown() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_START);
  CHECK(!w.holds(true));

  // A healthy primary relaying 3 of 4: not before the recovery time (2 h) ...
  traffic(w, t, 90 * MINUTE, 4);
  CHECK(w.active());
  // ... and soon after it.
  traffic(w, t, 45 * MINUTE, 4);
  CHECK(!w.active());
  CHECK(w.reason() == STANDBY_WHY_HEALTHY);
  CHECK(w.changes() == 1);
  CHECK(w.holds(true));
  CHECK(w.holds(false));
  CHECK(w.held() == 2);
  CHECK(w.ratioBase() > 0.70f && w.ratioBase() < 0.80f);
}

static void testUnscopedOnly() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  w.setFloods(STANDBY_FLOODS_UNSCOPED);
  traffic(w, t, 3 * HOUR, 0);
  CHECK(!w.active());
  CHECK(w.holds(true));
  CHECK(!w.holds(false));
}

static void standDown(StandbyWatch& w, uint32_t& t) {
  w.setPrimary(PRIMARY, t);
  traffic(w, t, 3 * HOUR, 5);   // relays 4 of 5
  CHECK(!w.active());
}

static void testPrimarySilentTakesOver() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.seed(12345);
  standDown(w, t);

  // The primary dies: every flood missed. At a baseline of 0.8 and ratio 0.5 it is tested against a
  // primary relaying 0.4: 0 of the last 20 (0.6^20 = 3.7e-5 < 1e-4), so 20 misses (200 s at a flood
  // every 10 s, while 1 of 20 is 4.9e-4, not enough), then the random delay (<= 60 s).
  uint32_t died = t;
  while (!w.active() && t - died < 10 * MINUTE) {
    flood(w, t, false);
  }
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_RATIO);
  CHECK(t - died >= 200 * SECOND);
  CHECK(t - died <= 200 * SECOND + 70 * SECOND);
  CHECK(!w.holds(true));

  // It comes back: stands down again only after the recovery time.
  uint32_t back = t;
  traffic(w, t, 60 * MINUTE, 5);
  CHECK(w.active());
  traffic(w, t, 70 * MINUTE, 5);
  CHECK(!w.active());
  CHECK(t - back >= 120 * MINUTE);
}

static void testQuietNightIsNotFailure() {
  StandbyWatch w;
  uint32_t t = 1000;
  standDown(w, t);
  idle(w, t, 10 * HOUR);
  CHECK(!w.active());
}

static void testBaselineAbsorbsAWeakPrimary() {
  // A primary that only ever relays 1 in 3 of what the standby hears is its normal, not a failure.
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  int k = 0;
  uint32_t end = t + 3 * HOUR;
  while ((int32_t)(end - t) > 0) {
    k++;
    flood(w, t, k % 3 == 0);
  }
  CHECK(!w.active());
  traffic(w, t, 2 * HOUR, 0);   // relaying more is fine too
  CHECK(!w.active());
}

static void testNeverHeardStaysActive() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  traffic(w, t, 5 * HOUR, 1);   // the primary never relays
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_START);
}

static void testFlapDoesNotFlap() {
  // The primary alternates 10 minutes dead and 10 minutes alive: once active, the standby stays active.
  StandbyWatch w;
  uint32_t t = 1000;
  standDown(w, t);
  for (int i = 0; i < 12; i++) {
    traffic(w, t, 10 * MINUTE, 1);
    traffic(w, t, 10 * MINUTE, 0);
  }
  CHECK(w.active());
  CHECK(w.changes() == 2);
}

static void testMargin() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.seed(99);
  standDown(w, t);

  // The link fades below 0 dB margin while the primary still relays: takes over after 15 min (+ delay).
  w.setMargin(true, -2.0f, t);
  traffic(w, t, 14 * MINUTE, 5);
  CHECK(!w.active());
  traffic(w, t, 3 * MINUTE, 5);
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_MARGIN);

  // A brief dip doesn't count.
  StandbyWatch w2;
  uint32_t t2 = 1000;
  standDown(w2, t2);
  w2.setMargin(true, -2.0f, t2);
  traffic(w2, t2, 10 * MINUTE, 5);
  w2.setMargin(true, 5.0f, t2);
  traffic(w2, t2, 10 * MINUTE, 5);
  w2.setMargin(true, -2.0f, t2);
  traffic(w2, t2, 10 * MINUTE, 5);
  CHECK(!w2.active());

  // Unknown margin (link stats off) is never failing.
  StandbyWatch w3;
  uint32_t t3 = 1000;
  standDown(w3, t3);
  w3.setMargin(false, -50.0f, t3);
  traffic(w3, t3, 60 * MINUTE, 5);
  CHECK(!w3.active());
}

static void testAdvert() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  w.setAdvertHours(3);
  // With the advert check on, it can't stand down before an advert is heard.
  traffic(w, t, 3 * HOUR, 5);
  CHECK(w.active());
  CHECK(advertFromPrimary(w, CLOCK_NOW - 60, t) == STANDBY_ADVERT_PINNED);
  traffic(w, t, 2 * HOUR + 30 * MINUTE, 5);
  CHECK(!w.active());

  // A replay of the same advert doesn't refresh it; silence past 3 h takes over (traffic still relayed).
  traffic(w, t, 1 * HOUR, 5);
  CHECK(advertFromPrimary(w, CLOCK_NOW - 60, t) == STANDBY_ADVERT_IGNORED);
  traffic(w, t, 1 * HOUR, 5);
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_ADVERT);
}

static void testAdvertKeyPinning() {
  uint32_t t = 1000;

  // Set by prefix: the first matching advert heard directly pins the full key; then only that key counts.
  StandbyWatch w;
  w.setPrimary(PRIMARY, t);
  CHECK(!w.isPinned());
  CHECK(w.isPrimaryKey(IMPOSTOR_KEY));
  CHECK(w.onAdvert(PRIMARY_KEY, false, CLOCK_NOW, CLOCK_NOW, t) == STANDBY_ADVERT_IGNORED);   // relayed
  CHECK(!w.isPinned());
  CHECK(w.advertAgeS(t) < 0);
  CHECK(advertFromPrimary(w, CLOCK_NOW, t) == STANDBY_ADVERT_PINNED);
  CHECK(w.isPinned());
  CHECK(memcmp(w.primaryKey(), PRIMARY_KEY, STANDBY_FULL_KEY_BYTES) == 0);
  CHECK(!w.isPrimaryKey(IMPOSTOR_KEY));
  CHECK(w.onAdvert(IMPOSTOR_KEY, true, CLOCK_NOW + 10, CLOCK_NOW, t) == STANDBY_ADVERT_IGNORED);
  CHECK(advertFromPrimary(w, CLOCK_NOW + 10, t) == STANDBY_ADVERT_COUNTED);

  // Setting the primary again forgets the pinned key.
  w.setPrimary(PRIMARY, t);
  CHECK(!w.isPinned());

  // Given in full: pinned from the start, so an impostor's advert never counts.
  StandbyWatch f;
  f.setPrimary(PRIMARY, t);
  CHECK(f.pinPrimary(PRIMARY_KEY));
  CHECK(f.onAdvert(IMPOSTOR_KEY, true, CLOCK_NOW, CLOCK_NOW, t) == STANDBY_ADVERT_IGNORED);
  CHECK(f.advertAgeS(t) < 0);
  CHECK(advertFromPrimary(f, CLOCK_NOW, t) == STANDBY_ADVERT_COUNTED);
  uint8_t wrong[STANDBY_FULL_KEY_BYTES];
  memcpy(wrong, PRIMARY_KEY, sizeof(wrong));
  wrong[0] ^= 1;
  CHECK(!f.pinPrimary(wrong));   // doesn't start with the prefix set

  // The first advert after a start must be recent by our clock: an old one replayed isn't taken.
  StandbyWatch r;
  r.setPrimary(PRIMARY, t);
  r.pinPrimary(PRIMARY_KEY);
  uint32_t day_old = CLOCK_NOW - (STANDBY_ADVERT_FRESH_H_DEF * 3600UL + 60);
  CHECK(advertFromPrimary(r, day_old, t) == STANDBY_ADVERT_IGNORED);
  CHECK(advertFromPrimary(r, CLOCK_NOW - 3600, t) == STANDBY_ADVERT_COUNTED);
  // With the advert check on, its hours are the limit.
  StandbyWatch h;
  h.setPrimary(PRIMARY, t);
  h.setAdvertHours(3);
  CHECK(advertFromPrimary(h, CLOCK_NOW - 4 * 3600UL, t) == STANDBY_ADVERT_IGNORED);
  CHECK(advertFromPrimary(h, CLOCK_NOW - 2 * 3600UL, t) == STANDBY_ADVERT_PINNED);
  // A primary's clock ahead of ours is fine.
  StandbyWatch a;
  a.setPrimary(PRIMARY, t);
  CHECK(advertFromPrimary(a, CLOCK_NOW + 7 * 86400UL, t) == STANDBY_ADVERT_PINNED);
  // Our clock not set: nothing to judge by, so it is taken.
  StandbyWatch u;
  u.setPrimary(PRIMARY, t);
  CHECK(u.onAdvert(PRIMARY_KEY, true, day_old, CLOCK_UNSET, t) == STANDBY_ADVERT_PINNED);

  // Off: nothing counts.
  StandbyWatch off;
  CHECK(off.onAdvert(PRIMARY_KEY, true, CLOCK_NOW, CLOCK_NOW, t) == STANDBY_ADVERT_IGNORED);
}

static void testCopiesAndCollisions() {
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);

  // The primary's copy first, then others' copies: one flood, relayed, counted once.
  uint8_t hash[STANDBY_HASH_BYTES];
  nextHash(hash);
  uint8_t by_primary[2] = {PRIMARY[0], PRIMARY[1]};
  w.onFlood(hash, by_primary, 1, 2, t);
  uint8_t after[4] = {PRIMARY[0], PRIMARY[1], OTHER_HOP[0], OTHER_HOP[1]};
  w.onFlood(hash, after, 2, 2, t + SECOND);
  uint8_t other[2] = {OTHER_HOP[0], OTHER_HOP[1]};
  w.onFlood(hash, other, 1, 2, t + 2 * SECOND);
  t += 30 * SECOND;
  w.tick(t);
  CHECK(w.relayed() == 1);
  CHECK(w.missed() == 0);

  // A 2-byte hash sharing only the primary's first byte isn't the primary.
  nextHash(hash);
  w.onFlood(hash, other, 1, 2, t);
  w.onFlood(hash, FAKE_HOP, 1, 2, t + SECOND);
  t += 30 * SECOND;
  w.tick(t);
  CHECK(w.missed() == 1);

  // With 1-byte hashes it is taken for the primary (the known limit of 1-byte paths).
  nextHash(hash);
  uint8_t one_other[1] = {OTHER_HOP[0]};
  uint8_t one_fake[1] = {FAKE_HOP[0]};
  w.onFlood(hash, one_other, 1, 1, t);
  w.onFlood(hash, one_fake, 1, 1, t + SECOND);
  t += 30 * SECOND;
  w.tick(t);
  CHECK(w.relayed() == 2);

  // A copy from the primary after the window: already counted missed, not counted again.
  nextHash(hash);
  w.onFlood(hash, other, 1, 2, t);
  t += 5 * SECOND;
  w.tick(t);
  w.onFlood(hash, by_primary, 1, 2, t);
  CHECK(w.missed() == 2);
  CHECK(w.relayed() == 2);
}

static void testTableFull() {
  // More floods at once than the table holds: no crash, the oldest waiting ones drop out uncounted.
  StandbyWatch w;
  uint32_t t = 1000;
  w.setPrimary(PRIMARY, t);
  uint8_t other[2] = {OTHER_HOP[0], OTHER_HOP[1]};
  for (int i = 0; i < 3 * STANDBY_PENDING; i++) {
    uint8_t hash[STANDBY_HASH_BYTES];
    nextHash(hash);
    w.onFlood(hash, other, 1, 2, t);
    t += 10;
  }
  t += 10 * SECOND;
  w.tick(t);
  CHECK(w.missed() == STANDBY_PENDING);
}

static void testSettings() {
  StandbyWatch w;
  CHECK(!w.setWindow(0));
  CHECK(w.setWindow(15));
  CHECK(!w.setWindow(16));
  CHECK(!w.setRatio(5));
  CHECK(w.setRatio(90));
  CHECK(!w.setN(9));
  CHECK(w.setN(STANDBY_N_MAX));
  CHECK(!w.setN(STANDBY_N_MAX + 1));
  CHECK(w.setMargin(-30));
  CHECK(!w.setMargin(31));
  CHECK(!w.setRecover(9));
  CHECK(w.setRecover(1440));
  CHECK(StandbyWatch::decodeLimit(7) == -7.5f);
  CHECK(StandbyWatch::decodeLimit(8) == -10.0f);
  CHECK(StandbyWatch::decodeLimit(12) == -20.0f);
}

// Floods for the given time with the primary relaying a share that drifts through the day
// (base +- swing, a sine over 24 h), as the mix of senders a standby hears changes.
static void driftingTraffic(StandbyWatch& w, uint32_t& t, uint32_t duration_ms, double base, double swing,
                            uint32_t& rng) {
  uint32_t end = t + duration_ms;
  while ((int32_t)(end - t) > 0) {
    rng = rng * 1103515245UL + 12345UL;
    double u = (double)((rng >> 8) & 0xFFFF) / 65536.0;
    double phase = (double)(t % (24 * HOUR)) / (double)(24 * HOUR);
    double p = base + swing * sin(2 * 3.14159265 * phase);
    flood(w, t, u < p);
  }
}

static void testLowBaselineDrift() {
  // A primary the standby hears relaying 0.3 of floods, drifting 0.2 to 0.4 through the day, for a week:
  // never taken for failed. (Tested against ratio x baseline, not the baseline: over 100+ floods a dip
  // to 2/3 of the baseline would otherwise look significant.)
  StandbyWatch w;
  uint32_t t = 1000;
  uint32_t rng = 7;
  w.setPrimary(PRIMARY, t);
  driftingTraffic(w, t, 7 * 24 * HOUR, 0.3, 0.1, rng);
  CHECK(!w.active());
  CHECK(w.changes() == 1);

  // Then it dies: caught, though 20 floods prove little at 0.3 (0.85^20 = 0.04): over 80 (0.85^80 = 2e-6).
  uint32_t died = t;
  while (!w.active() && t - died < 60 * MINUTE) {
    flood(w, t, false);
  }
  CHECK(w.active());
  CHECK(w.reason() == STANDBY_WHY_RATIO);
  CHECK(t - died <= 20 * MINUTE);
}

static void testBinomialTail() {
  CHECK(fabs(StandbyWatch::binomialTail(0, 20, 0.4) - pow(0.6, 20)) < 1e-12);
  CHECK(fabs(StandbyWatch::binomialTail(1, 2, 0.5) - 0.75) < 1e-12);
  CHECK(StandbyWatch::binomialTail(20, 20, 0.4) == 1.0);
  CHECK(StandbyWatch::binomialTail(-1, 20, 0.4) == 0.0);
  // P(X <= 2 | 20, 0.3) = 0.0355
  CHECK(fabs(StandbyWatch::binomialTail(2, 20, 0.3) - 0.0355) < 0.0005);
}

static void testClockWrap() {
  // millis() wrapping during standby changes nothing.
  StandbyWatch w;
  uint32_t t = 0xFFFFFFFFUL - 4 * HOUR;
  standDown(w, t);
  traffic(w, t, 3 * HOUR, 5);   // wraps in here
  CHECK(!w.active());
  traffic(w, t, 6 * MINUTE, 1);
  CHECK(w.active());
}

int main() {
  makeKeys();
  testOffDoesNothing();
  testStartsActiveThenStandsDown();
  testUnscopedOnly();
  testPrimarySilentTakesOver();
  testQuietNightIsNotFailure();
  testBaselineAbsorbsAWeakPrimary();
  testNeverHeardStaysActive();
  testFlapDoesNotFlap();
  testMargin();
  testAdvert();
  testAdvertKeyPinning();
  testCopiesAndCollisions();
  testTableFull();
  testSettings();
  testClockWrap();
  testLowBaselineDrift();
  testBinomialTail();
  if (fails == 0) {
    printf("test_standby: all passed\n");
    return 0;
  }
  printf("test_standby: %d failed\n", fails);
  return 1;
}
