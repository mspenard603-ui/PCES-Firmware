// Host test for src/helpers/SourceFairness and the airtime reserve's heavy-sources-first stage
// (pces.reserve, docs/pces/airtime-reserve_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tf test/pces/test_fairness.cpp
//       src/helpers/SourceFairness.cpp src/helpers/AirtimeReserve.cpp && /tmp/tf   (one line)
#include "SourceFairness.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t PACKET_MS = 250;   // about a 50-byte flood at SF7 / 62.5 kHz
static const float AF_DEFAULT = 1.0f;    // 30 s own TX allowance a minute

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

// What MyMesh::allowPacketForward does for an unscoped flood when only fairness decides: drop it if
// its source is over its limit, record it either way. Returns true when it was forwarded.
static bool offer(SourceFairness& f, const FairSource& source, bool heavy_first) {
  bool drop = heavy_first && f.overLimit(source, PACKET_MS);
  f.record(source, PACKET_MS, !drop);
  return !drop;
}

// The same through the reserve, as MyMesh does it.
static ReserveVerdict offerReserve(AirtimeReserve& r, SourceFairness& f, uint8_t pct, const FairSource& source) {
  bool heavy = f.overLimit(source, PACKET_MS);
  ReserveVerdict verdict = r.checkUnscoped(pct, AF_DEFAULT, PACKET_MS, heavy);
  f.record(source, PACKET_MS, verdict == RESERVE_PASS);
  return verdict;
}

// Brings the reserve's channel figure to about channel_ms in the last minute (decoded packets only).
static void loadChannel(AirtimeReserve& r, uint32_t* now, uint32_t* rx, uint32_t channel_ms) {
  const int SECONDS = 55;
  for (int s = 0; s < SECONDS; s++) {
    *now += 1000;
    *rx += channel_ms / SECONDS;
    r.update(*now, 0, *rx);
  }
}

int main() {
  // Text form.
  {
    char text[FAIR_TEXT_SIZE];
    sender(0x7C, 0xF7).format(text);
    CHECK(strcmp(text, "Sndr:7C>F7") == 0);
    key(0x1F2E3D4C).format(text);
    CHECK(strcmp(text, "Key:1F2E3D4C") == 0);
    FairSource wide = sender(0x01, 0x00);
    wide.relay_len = 3;
    wide.relay[0] = 0xAB;
    wide.relay[1] = 0xCD;
    wide.relay[2] = 0xEF;
    wide.format(text);
    CHECK(strcmp(text, "Sndr:01>ABCDEF") == 0);
    CHECK(strlen(text) < FAIR_TEXT_SIZE);
    FairSource channel = sender(0x11, 0x44);
    channel.kind = FAIR_KIND_CHANNEL;
    channel.format(text);
    CHECK(strcmp(text, "Chan:11>44") == 0);
    FairSource type = sender(0x03, 0xF7);
    type.kind = FAIR_KIND_TYPE;
    type.format(text);
    CHECK(strcmp(text, "Type:03>F7") == 0);
    FairSource direct = key(0x01020304);
    direct.kind = FAIR_KIND_TYPE;
    direct.id_len = 1;
    direct.format(text);
    CHECK(strcmp(text, "Type:01") == 0);
  }

  // Same hash through another first relay is another source; same both is the same source.
  {
    CHECK(sender(0x7C, 0xF7).sameAs(sender(0x7C, 0xF7)));
    CHECK(!sender(0x7C, 0xF7).sameAs(sender(0x7C, 0x44)));
    CHECK(!sender(0x7C, 0xF7).sameAs(key(0x7CF70000)));
  }

  // overLimit changes nothing; record counts demand always and forwarded only when forwarded.
  {
    SourceFairness f;
    f.update(1000);
    CHECK(!f.overLimit(sender(0x01, 0xF7), PACKET_MS));
    CHECK(f.activeSources() == 0);
    f.record(sender(0x01, 0xF7), PACKET_MS, false);
    int index = f.busiest(0);
    CHECK(index >= 0);
    CHECK(f.demandAt(index) == PACKET_MS);
    CHECK(f.forwardedAt(index) == 0);
    f.record(sender(0x01, 0xF7), PACKET_MS, true);
    CHECK(f.demandAt(index) == 2 * PACKET_MS);
    CHECK(f.forwardedAt(index) == PACKET_MS);
  }

  // One heavy source among nine light ones: the heavy one is held to twice what the others average,
  // the light ones all pass.
  {
    SourceFairness f;
    uint32_t now = 1000;
    f.update(now);
    int heavy_pass = 0;
    int light_drop = 0;
    // 50 s: the heavy source sends one flood a second, each light source one every 10 s.
    for (int s = 0; s < 50; s++) {
      now += 1000;
      f.update(now);
      if (offer(f, sender(0xAA, 0xF7), true)) {
        heavy_pass++;
      }
      if (s % 10 == 0) {
        for (uint8_t i = 1; i <= 9; i++) {
          if (!offer(f, sender(i, 0x44), true)) {
            light_drop++;
          }
        }
      }
    }
    CHECK(light_drop == 0);
    // Each light source sent 5 floods, so the heavy one's limit is 10 floods' airtime.
    int heavy = f.busiest(0);
    CHECK(heavy >= 0);
    CHECK(f.sourceAt(heavy).sameAs(sender(0xAA, 0xF7)));
    CHECK(f.demandAt(heavy) == 50 * PACKET_MS);
    CHECK(f.activeSources() == 10);
    CHECK(f.shareAt(heavy) == 5 * PACKET_MS * FAIR_HEADROOM);
    CHECK(f.forwardedAt(heavy) <= f.shareAt(heavy));
    CHECK(heavy_pass == 10);
  }

  // Alone: no limit. Once another source appears, the first is held to twice the newcomer's demand,
  // here the floor; the newcomer passes.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 40; i++) {
      CHECK(offer(f, sender(0x01, 0xF7), true));
    }
    CHECK(offer(f, sender(0x02, 0xF7), true));
    CHECK(!offer(f, sender(0x01, 0xF7), true));
    CHECK(f.shareAt(f.busiest(0)) == FAIR_FLOOR_MS);
  }

  // The floor: a source is never held below FAIR_FLOOR_MS, however many sources there are.
  {
    SourceFairness f;
    f.update(1000);
    for (uint8_t i = 1; i <= 20; i++) {
      offer(f, sender(i, 0x44), true);
    }
    // The others average one flood each; twice that is 500 ms, below the floor of 1500 ms. Source 01
    // already had 250 ms forwarded: five more fit.
    int passed = 0;
    for (int i = 0; i < 10; i++) {
      if (offer(f, sender(0x01, 0x44), true)) {
        passed++;
      }
    }
    CHECK(passed == 5);
  }

  // The window slides: a minute later the heavy source's airtime has aged out and it passes again.
  {
    SourceFairness f;
    uint32_t now = 1000;
    f.update(now);
    for (uint8_t i = 1; i <= 9; i++) {
      offer(f, sender(i, 0x44), true);
    }
    for (int i = 0; i < 30; i++) {
      offer(f, sender(0xAA, 0xF7), true);
    }
    CHECK(f.overLimit(sender(0xAA, 0xF7), PACKET_MS));
    now += RESERVE_WINDOW_MS + RESERVE_SLOT_MS;
    f.update(now);
    CHECK(f.activeSources() == 0);
    CHECK(!f.overLimit(sender(0xAA, 0xF7), PACKET_MS));
  }

  // Table full: a new source replaces the lightest, never the busiest.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 10; i++) {
      f.record(sender(0xAA, 0xF7), PACKET_MS, true);
    }
    for (int i = 0; i < FAIR_SOURCES - 1; i++) {
      f.record(key(0x10000000UL + i), PACKET_MS, true);
      f.record(key(0x10000000UL + i), PACKET_MS, true);
    }
    for (int i = 0; i < 5; i++) {
      f.record(key(0x20000000UL + i), PACKET_MS, true);
    }
    CHECK(f.activeSources() == FAIR_SOURCES);
    int top = f.busiest(0);
    CHECK(top >= 0);
    CHECK(f.sourceAt(top).sameAs(sender(0xAA, 0xF7)));
    CHECK(f.demandAt(top) == 10 * PACKET_MS);
  }

  // busiest(): ranks by demand, each source once (ties too), -1 past the last.
  {
    SourceFairness f;
    f.update(1000);
    for (int i = 0; i < 3; i++) f.record(sender(0x03, 0x44), PACKET_MS, true);
    for (int i = 0; i < 5; i++) f.record(sender(0x05, 0x44), PACKET_MS, true);
    f.record(sender(0x01, 0x44), PACKET_MS, true);
    f.record(sender(0x02, 0x44), PACKET_MS, true);
    CHECK(f.sourceAt(f.busiest(0)).sameAs(sender(0x05, 0x44)));
    CHECK(f.sourceAt(f.busiest(1)).sameAs(sender(0x03, 0x44)));
    int third = f.busiest(2);
    int fourth = f.busiest(3);
    CHECK(third >= 0 && fourth >= 0 && third != fourth);
    CHECK(f.busiest(4) == -1);
  }

  // The reserve's three stages at pces.reserve 80: the hard limit is 20 % of the channel (12 s a minute),
  // heavy sources give way from half of it (6 s).
  {
    const uint8_t RESERVE = 80;
    // Under half the hard limit (4 s busy): even a source far over its limit passes.
    {
      AirtimeReserve r;
      SourceFairness f;
      uint32_t now = 1000;
      uint32_t rx = 0;
      r.update(now, 0, rx);
      f.update(now);
      loadChannel(r, &now, &rx, 4000);
      offerReserve(r, f, RESERVE, sender(0x01, 0x44));
      for (int i = 0; i < 20; i++) {
        CHECK(offerReserve(r, f, RESERVE, sender(0xAA, 0xF7)) == RESERVE_PASS);
      }
      CHECK(r.n_drop_heavy == 0);
    }
    // Past half the hard limit (9 s busy): the heavy source is held back, a light one passes.
    {
      AirtimeReserve r;
      SourceFairness f;
      uint32_t now = 1000;
      uint32_t rx = 0;
      r.update(now, 0, rx);
      f.update(now);
      loadChannel(r, &now, &rx, 9000);
      for (uint8_t i = 1; i <= 5; i++) {
        CHECK(offerReserve(r, f, RESERVE, sender(i, 0x44)) == RESERVE_PASS);
      }
      int heavy_drops = 0;
      for (int i = 0; i < 20; i++) {
        if (offerReserve(r, f, RESERVE, sender(0xAA, 0xF7)) == RESERVE_DROP_HEAVY) {
          heavy_drops++;
        }
      }
      // The others average 250 ms, so the floor (1500 ms, six floods) applies: 14 of 20 dropped.
      CHECK(heavy_drops == 14);
      CHECK(r.n_drop_heavy == 14);
      CHECK(offerReserve(r, f, RESERVE, sender(0x06, 0x44)) == RESERVE_PASS);
      CHECK(r.saved_ms == 14 * PACKET_MS);
    }
    // Past the hard limit (13 s busy): every unscoped flood is dropped, light or heavy.
    {
      AirtimeReserve r;
      SourceFairness f;
      uint32_t now = 1000;
      uint32_t rx = 0;
      r.update(now, 0, rx);
      f.update(now);
      loadChannel(r, &now, &rx, 13000);
      CHECK(offerReserve(r, f, RESERVE, sender(0x01, 0x44)) == RESERVE_DROP_CHANNEL);
      CHECK(r.n_drop_heavy == 0);
      // Its demand is still counted.
      CHECK(f.demandAt(f.busiest(0)) == PACKET_MS);
      CHECK(f.forwardedAt(f.busiest(0)) == 0);
    }
    // Reserve 0: off, whatever the load and the source.
    {
      AirtimeReserve r;
      SourceFairness f;
      uint32_t now = 1000;
      uint32_t rx = 0;
      r.update(now, 0, rx);
      f.update(now);
      loadChannel(r, &now, &rx, 50000);
      offerReserve(r, f, 0, sender(0x01, 0x44));
      for (int i = 0; i < 20; i++) {
        CHECK(offerReserve(r, f, 0, sender(0xAA, 0xF7)) == RESERVE_PASS);
      }
    }
    // Reserve 100: every unscoped flood dropped, as in 1.1.1.
    {
      AirtimeReserve r;
      SourceFairness f;
      uint32_t now = 1000;
      r.update(now, 0, 0);
      CHECK(offerReserve(r, f, 100, sender(0x01, 0x44)) == RESERVE_DROP_TX);
    }
  }

  if (fails == 0) {
    printf("test_fairness: all passed\n");
    return 0;
  }
  printf("test_fairness: %d failed\n", fails);
  return 1;
}
