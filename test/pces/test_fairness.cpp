// Host test for src/helpers/SourceFairness (pces.fair, docs/pces/fairness.md) and
// AirtimeReserve::loadPct.
//   g++ -std=c++17 -I src/helpers -o /tmp/tf test/pces/test_fairness.cpp
//       src/helpers/SourceFairness.cpp src/helpers/AirtimeReserve.cpp && /tmp/tf   (one line)
#include "SourceFairness.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t PACKET_MS = 250;   // about a 50-byte flood at SF7 / 62.5 kHz
static const bool LOADED = true;
static const bool QUIET = false;

static FairSource sender(uint8_t hash, uint8_t relay) {
  FairSource s;
  s.clear();
  s.kind = FAIR_KIND_SENDER;
  s.id_len = 1;
  s.id[0] = hash;
  s.relay_len = 1;
  s.relay[0] = relay;
  return s;
}

static FairSource key(uint32_t prefix) {
  FairSource s;
  s.clear();
  s.kind = FAIR_KIND_KEY;
  s.id_len = 4;
  s.id[0] = (uint8_t)(prefix >> 24);
  s.id[1] = (uint8_t)(prefix >> 16);
  s.id[2] = (uint8_t)(prefix >> 8);
  s.id[3] = (uint8_t)prefix;
  return s;
}

int main() {
  // Text form.
  {
    char text[FAIR_TEXT_SIZE];
    sender(0x7C, 0xF7).format(text);
    CHECK(strcmp(text, "S:7C>F7") == 0);
    key(0x1F2E3D4C).format(text);
    CHECK(strcmp(text, "K:1F2E3D4C") == 0);
    FairSource wide = sender(0x01, 0x00);
    wide.relay_len = 3;
    wide.relay[0] = 0xAB;
    wide.relay[1] = 0xCD;
    wide.relay[2] = 0xEF;
    wide.format(text);
    CHECK(strcmp(text, "S:01>ABCDEF") == 0);
    CHECK(strlen(text) < FAIR_TEXT_SIZE);
  }

  // Same hash through another first relay is another source; same both is the same source.
  {
    CHECK(sender(0x7C, 0xF7).sameAs(sender(0x7C, 0xF7)));
    CHECK(!sender(0x7C, 0xF7).sameAs(sender(0x7C, 0x44)));
    CHECK(!sender(0x7C, 0xF7).sameAs(key(0x7CF70000)));
  }

  // Not loaded: everything passes, however heavy one source is.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 100; i++) {
      CHECK(f.check(sender(0x01, 0xF7), PACKET_MS, QUIET) == FAIR_PASS);
    }
    CHECK(f.n_pass == 100);
    CHECK(f.n_drop == 0);
  }

  // Loaded, one heavy source among nine light ones: the heavy one is held to its share, the light
  // ones all pass.
  {
    SourceFairness f;
    uint32_t now = 1000;
    f.update(now);
    int heavy_pass = 0;
    int heavy_drop = 0;
    int light_drop = 0;
    // 50 s: the heavy source sends one flood a second, each light source one every 10 s.
    for (int s = 0; s < 50; s++) {
      now += 1000;
      f.update(now);
      if (f.check(sender(0xAA, 0xF7), PACKET_MS, LOADED) == FAIR_PASS) {
        heavy_pass++;
      } else {
        heavy_drop++;
      }
      if (s % 10 == 0) {
        for (uint8_t i = 1; i <= 9; i++) {
          if (f.check(sender(i, 0x44), PACKET_MS, LOADED) == FAIR_DROP) {
            light_drop++;
          }
        }
      }
    }
    CHECK(light_drop == 0);
    CHECK(heavy_drop > 0);
    CHECK(heavy_pass > 0);
    // The heavy source's limit is twice what the others average: each light source sent 5 floods,
    // so 10 floods' airtime. What it was forwarded stays within that.
    int heavy = f.busiest(0);
    CHECK(heavy >= 0);
    CHECK(f.sourceAt(heavy).sameAs(sender(0xAA, 0xF7)));
    CHECK(f.demandAt(heavy) == 50 * PACKET_MS);
    CHECK(f.activeSources() == 10);
    CHECK(f.shareAt(heavy) == 5 * PACKET_MS * FAIR_HEADROOM);
    CHECK(f.forwardedAt(heavy) <= f.shareAt(heavy));
    CHECK(heavy_pass == 10);
    CHECK(f.n_drop == (uint32_t)heavy_drop);
    CHECK(f.saved_ms == (uint32_t)heavy_drop * PACKET_MS);
  }

  // Alone on the channel: no limit. Once another source appears, the first is held to twice the
  // newcomer's demand, here the floor; the newcomer passes.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 40; i++) {
      CHECK(f.check(sender(0x01, 0xF7), PACKET_MS, LOADED) == FAIR_PASS);
    }
    CHECK(f.n_drop == 0);
    CHECK(f.check(sender(0x02, 0xF7), PACKET_MS, LOADED) == FAIR_PASS);
    CHECK(f.check(sender(0x01, 0xF7), PACKET_MS, LOADED) == FAIR_DROP);
    CHECK(f.shareAt(f.busiest(0)) == FAIR_FLOOR_MS);
  }

  // The floor: a source is never held below FAIR_FLOOR_MS, however many sources there are.
  {
    SourceFairness f;
    f.update(1000);
    for (uint8_t i = 1; i <= 20; i++) {
      f.check(sender(i, 0x44), PACKET_MS, LOADED);
    }
    // The others average one packet each; with headroom 2 that is 500 ms, below the floor.
    int passed = 0;
    for (int i = 0; i < 10; i++) {
      if (f.check(sender(0x01, 0x44), PACKET_MS, LOADED) == FAIR_PASS) {
        passed++;
      }
    }
    // Source 01 already had 250 ms; the floor lets it reach 1500 ms: five more.
    CHECK(passed == 5);
  }

  // Demand noted from an earlier drop counts against the share but not as forwarded.
  {
    SourceFairness f;
    f.update(1000);
    f.noteDemand(sender(0x01, 0xF7), PACKET_MS);
    int index = f.busiest(0);
    CHECK(index >= 0);
    CHECK(f.demandAt(index) == PACKET_MS);
    CHECK(f.forwardedAt(index) == 0);
    CHECK(f.n_pass == 0);
  }

  // The window slides: a minute later the heavy source's airtime has aged out and it passes again.
  {
    SourceFairness f;
    uint32_t now = 1000;
    f.update(now);
    for (uint8_t i = 1; i <= 9; i++) {
      f.check(sender(i, 0x44), PACKET_MS, LOADED);
    }
    for (int i = 0; i < 30; i++) {
      f.check(sender(0xAA, 0xF7), PACKET_MS, LOADED);
    }
    CHECK(f.check(sender(0xAA, 0xF7), PACKET_MS, LOADED) == FAIR_DROP);
    now += RESERVE_WINDOW_MS + RESERVE_SLOT_MS;
    f.update(now);
    CHECK(f.activeSources() == 0);
    CHECK(f.check(sender(0xAA, 0xF7), PACKET_MS, LOADED) == FAIR_PASS);
  }

  // Table full: a new source replaces the lightest, never the busiest.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 10; i++) {
      f.check(sender(0xAA, 0xF7), PACKET_MS, QUIET);
    }
    for (int i = 0; i < FAIR_SOURCES - 1; i++) {
      f.check(key(0x10000000UL + i), PACKET_MS, QUIET);
      f.check(key(0x10000000UL + i), PACKET_MS, QUIET);
    }
    // Full now. One more with a single packet each time: each replaces another newcomer or a
    // two-packet key, never 0xAA.
    for (int i = 0; i < 5; i++) {
      f.check(key(0x20000000UL + i), PACKET_MS, QUIET);
    }
    CHECK(f.activeSources() == FAIR_SOURCES);
    int top = f.busiest(0);
    CHECK(top >= 0);
    CHECK(f.sourceAt(top).sameAs(sender(0xAA, 0xF7)));
    CHECK(f.demandAt(top) == 10 * PACKET_MS);
  }

  // busiest(): ranks by demand, -1 past the last active source.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 3; i++) f.check(sender(0x03, 0x44), PACKET_MS, QUIET);
    for (int i = 0; i < 5; i++) f.check(sender(0x05, 0x44), PACKET_MS, QUIET);
    f.check(sender(0x01, 0x44), PACKET_MS, QUIET);
    CHECK(f.sourceAt(f.busiest(0)).sameAs(sender(0x05, 0x44)));
    CHECK(f.sourceAt(f.busiest(1)).sameAs(sender(0x03, 0x44)));
    CHECK(f.sourceAt(f.busiest(2)).sameAs(sender(0x01, 0x44)));
    CHECK(f.busiest(3) == -1);
  }

  // busiest() with ties lists each source once.
  {
    SourceFairness f;
    f.update(1000);
    f.check(sender(0x01, 0x44), PACKET_MS, QUIET);
    f.check(sender(0x02, 0x44), PACKET_MS, QUIET);
    f.check(sender(0x03, 0x44), PACKET_MS, QUIET);
    int a = f.busiest(0);
    int b = f.busiest(1);
    int c = f.busiest(2);
    CHECK(a >= 0 && b >= 0 && c >= 0);
    CHECK(a != b && b != c && a != c);
    CHECK(f.busiest(3) == -1);
  }

  // AirtimeReserve::loadPct: the larger of own TX over its allowance and channel over the window.
  {
    AirtimeReserve r;
    uint32_t now = 1000;
    uint32_t tx = 0;
    uint32_t rx = 0;
    r.update(now, tx, rx);
    for (int s = 0; s < 55; s++) {
      now += 1000;
      tx += 100;   // 5.5 s of own TX over the 55 s
      rx += 200;   // 11 s of decoded packets
      r.update(now, tx, rx);
    }
    // af 1: TX 5500 / 30000 = 18 %, channel (5500 + 11000) / 60000 = 27 %: 27.
    CHECK(r.loadPct(1.0f) == 27);
    // af 9: TX 5500 / 6000 = 91 %: 91.
    CHECK(r.loadPct(9.0f) == 91);
  }

  if (fails == 0) {
    printf("test_fairness: all passed\n");
    return 0;
  }
  printf("test_fairness: %d failed\n", fails);
  return 1;
}
