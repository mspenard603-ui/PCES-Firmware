// Host test for src/helpers/FloodPrune (docs/pces/flood-prune_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tfp test/pces/test_floodprune.cpp src/helpers/FloodPrune.cpp && /tmp/tfp
#include "FloodPrune.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t NOW = 1800000000;          // a set clock (2027)
static const uint32_t UNSET = 1715000000;        // MeshCore's default date after a reboot (2024)
static const uint32_t HOUR = 3600;

// 2-byte paths: C606 then the last hop.
static const uint8_t FROM_8806[] = {0xC6, 0x06, 0x88, 0x06};
static const uint8_t FROM_A18A[] = {0xC6, 0x06, 0xA1, 0x8A};
static const uint8_t FROM_OTHER[] = {0x88, 0x06, 0x3C, 0x5B};   // 8806 earlier in the path only
// 1-byte path ending 88; 3-byte path ending 8806xx.
static const uint8_t ONE_BYTE[] = {0xC6, 0x88};
static const uint8_t THREE_BYTE[] = {0xC6, 0x06, 0x01, 0x88, 0x06, 0xCC};

int main() {
  FloodPrune p;
  char text[200];

  // Defaults: off, no hops, 48 h lapse. Nothing is blocked.
  CHECK(p.mode() == GUARD_OFF);
  CHECK(p.count() == 0);
  CHECK(p.expireHours() == PRUNE_EXPIRE_H_DEF);
  CHECK(p.state(NOW) == PRUNE_MODE_OFF);
  CHECK(!p.blocks(FROM_8806, 2, 2, NOW));

  // The list: 2- and 3-byte hashes, case ignored; anything else refused and the list kept.
  CHECK(p.setList("8806,a18a", NOW) == PRUNE_SET_OK);
  CHECK(p.count() == 2);
  p.formatList(text, sizeof(text));
  CHECK(strcmp(text, "8806,A18A") == 0);
  CHECK(p.setList("88", NOW) == PRUNE_SET_BAD_LIST);            // 1 byte
  CHECK(p.setList("8806,A18", NOW) == PRUNE_SET_BAD_LIST);      // odd digits
  CHECK(p.setList("8806,,A18A", NOW) == PRUNE_SET_BAD_LIST);    // empty item
  CHECK(p.setList("8806ZZ", NOW) == PRUNE_SET_BAD_LIST);        // not hex
  CHECK(p.setList("88060102", NOW) == PRUNE_SET_BAD_LIST);      // 4 bytes
  CHECK(p.setList("8806,", NOW) == PRUNE_SET_BAD_LIST);         // trailing comma
  CHECK(p.setList("0001,0002,0003,0004,0005,0006,0007,0008,0009,000A,000B,000C,000D,000E,000F,0010,0011",
                  NOW) == PRUNE_SET_BAD_LIST);                  // 17 hops
  CHECK(p.count() == 2);
  p.formatList(text, sizeof(text));
  CHECK(strcmp(text, "8806,A18A") == 0);

  // Count mode: matches counted, nothing blocked.
  p.setMode(GUARD_COUNT);
  CHECK(p.state(NOW) == PRUNE_ACTIVE);
  CHECK(!p.blocks(FROM_8806, 2, 2, NOW));
  CHECK(p.matched() == 1);
  CHECK(p.dropped() == 0);

  // On: a flood from a listed hop is blocked; one that only passed it earlier is not.
  p.setMode(GUARD_ON);
  CHECK(p.blocks(FROM_8806, 2, 2, NOW));
  CHECK(p.blocks(FROM_A18A, 2, 2, NOW));
  CHECK(!p.blocks(FROM_OTHER, 2, 2, NOW));
  CHECK(p.matched() == 3);
  CHECK(p.dropped() == 2);

  // An empty path (straight from the sender) is never blocked.
  CHECK(!p.blocks(FROM_8806, 0, 2, NOW));

  // 1-byte paths never match a 2-byte hop; 3-byte paths match on their first 2 bytes.
  CHECK(!p.blocks(ONE_BYTE, 2, 1, NOW));
  CHECK(p.blocks(THREE_BYTE, 2, 3, NOW));

  // A 3-byte hop doesn't match a 2-byte path.
  FloodPrune wide;
  wide.setMode(GUARD_ON);
  CHECK(wide.setList("8806CC", NOW) == PRUNE_SET_OK);
  CHECK(!wide.blocks(FROM_8806, 2, 2, NOW));
  CHECK(wide.blocks(THREE_BYTE, 2, 3, NOW));

  // Counts per hop, most first.
  p.formatCounts(text, sizeof(text));
  CHECK(strcmp(text, "8806 3, A18A 1") == 0);
  p.formatCounts(text, 8);          // too little room: whole items only
  CHECK(strcmp(text, "8806 3") == 0);
  p.clearCounts();
  CHECK(p.matched() == 0);
  CHECK(p.dropped() == 0);
  p.formatCounts(text, sizeof(text));
  CHECK(strcmp(text, "") == 0);

  // The lapse: 48 h after the list was set, nothing is blocked; setting it again restarts it.
  CHECK(p.secondsLeft(NOW + HOUR) == 47 * HOUR);
  CHECK(p.state(NOW + 48 * HOUR - 1) == PRUNE_ACTIVE);
  CHECK(p.state(NOW + 48 * HOUR) == PRUNE_EXPIRED);
  CHECK(!p.blocks(FROM_8806, 2, 2, NOW + 48 * HOUR));
  CHECK(p.secondsLeft(NOW + 48 * HOUR) == 0);
  CHECK(p.setList("8806,A18A", NOW + 48 * HOUR) == PRUNE_SET_OK);
  CHECK(p.blocks(FROM_8806, 2, 2, NOW + 48 * HOUR));
  // Changing the lapse doesn't restart it.
  CHECK(p.setExpireHours(1));
  CHECK(p.state(NOW + 49 * HOUR) == PRUNE_EXPIRED);
  CHECK(!p.setExpireHours(PRUNE_EXPIRE_H_MAX + 1));
  CHECK(p.expireHours() == 1);

  // A clock that went back (a reboot to 2024): no pruning.
  CHECK(p.setExpireHours(48));
  CHECK(p.state(UNSET) == PRUNE_CLOCK_NOT_SET);
  CHECK(!p.blocks(FROM_8806, 2, 2, UNSET));

  // Setting a list without a clock: refused while a lapse is set; allowed with no lapse (0).
  FloodPrune nc;
  nc.setMode(GUARD_ON);
  CHECK(nc.setList("8806", UNSET) == PRUNE_SET_NO_CLOCK);
  CHECK(nc.count() == 0);
  CHECK(nc.setList("none", UNSET) == PRUNE_SET_OK);   // clearing needs no clock
  CHECK(nc.setExpireHours(0));
  CHECK(nc.setList("8806", UNSET) == PRUNE_SET_OK);
  CHECK(nc.state(UNSET) == PRUNE_ACTIVE);
  CHECK(nc.blocks(FROM_8806, 2, 2, UNSET));
  CHECK(nc.secondsLeft(UNSET) == 0);
  // Its set time is unknown, so giving it a lapse later leaves it lapsed.
  CHECK(nc.setExpireHours(48));
  CHECK(nc.state(NOW) == PRUNE_EXPIRED);

  // "none" empties the list.
  CHECK(p.setList("none", NOW) == PRUNE_SET_OK);
  CHECK(p.count() == 0);
  CHECK(p.state(NOW) == PRUNE_NO_HOPS);
  p.formatList(text, sizeof(text));
  CHECK(strcmp(text, "none") == 0);

  // Saved and restored: settings and list, not the counts.
  FloodPrune a;
  a.setMode(GUARD_COUNT);
  a.setExpireHours(72);
  a.setList("8806,A18A,3C5B01", NOW);
  a.blocks(FROM_8806, 2, 2, NOW);
  uint8_t saved[PRUNE_SAVED_MAX];
  size_t len = a.save(saved, sizeof(saved));
  CHECK(len == PRUNE_SAVED_HEADER + 3 * 4);
  FloodPrune b;
  CHECK(b.restore(saved, len));
  CHECK(b.mode() == GUARD_COUNT);
  CHECK(b.expireHours() == 72);
  CHECK(b.setAt() == NOW);
  CHECK(b.count() == 3);
  CHECK(b.matched() == 0);
  b.formatList(text, sizeof(text));
  CHECK(strcmp(text, "8806,A18A,3C5B01") == 0);
  CHECK(a.save(saved, 4) == 0);                 // no room

  // Damaged records: everything off and empty.
  CHECK(!b.restore(saved, 5));
  CHECK(b.mode() == GUARD_OFF);
  CHECK(b.count() == 0);
  CHECK(b.expireHours() == PRUNE_EXPIRE_H_DEF);
  uint8_t bad[PRUNE_SAVED_MAX];
  memcpy(bad, saved, len);
  bad[0] = 7;                                   // unknown mode
  CHECK(!b.restore(bad, len));
  memcpy(bad, saved, len);
  bad[7] = 4;                                   // more hops than saved
  CHECK(!b.restore(bad, len));
  memcpy(bad, saved, len);
  bad[PRUNE_SAVED_HEADER] = 1;                  // a 1-byte hop
  CHECK(!b.restore(bad, len));
  CHECK(b.count() == 0);

  // Purge on hear (v1.1.11): a listed neighbor's copy heard while this repeater's relay is queued.
  {
    FloodPrune q;
    CHECK(q.setList("8806", NOW) == PRUNE_SET_OK);
    q.setMode(GUARD_COUNT);
    CHECK(!q.purges(FROM_8806, 2, 2, NOW));      // counted, relay kept
    CHECK(q.queued() == 1);
    CHECK(q.purged() == 0);
    CHECK(q.matched() == 0);                     // first-copy matches are counted apart
    q.setMode(GUARD_ON);
    CHECK(q.purges(FROM_8806, 2, 2, NOW));       // dropped
    CHECK(!q.purges(FROM_A18A, 2, 2, NOW));      // not listed: the relay goes out
    CHECK(!q.purges(FROM_OTHER, 2, 2, NOW));     // listed hop earlier in the path only
    CHECK(!q.purges(ONE_BYTE, 2, 1, NOW));       // 1-byte hashes never match
    CHECK(!q.purges(FROM_8806, 0, 2, NOW));      // straight from the sender
    CHECK(!q.purges(FROM_8806, 2, 2, NOW + 49 * HOUR));   // list lapsed
    CHECK(q.queued() == 2);
    CHECK(q.purged() == 1);
    q.formatCounts(text, sizeof(text));
    CHECK(strcmp(text, "8806 2") == 0);          // per hop: both kinds of match
    q.clearCounts();
    CHECK(q.queued() == 0);
    CHECK(q.purged() == 0);

    // Own relay: a flood whose path ends with this repeater's hash.
    const uint8_t self[] = {0x64, 0xAD, 0x11};
    const uint8_t relay[] = {0x60, 0x79, 0x64, 0xAD};
    const uint8_t earlier[] = {0x64, 0xAD, 0xF7, 0xC3};
    CHECK(FloodPrune::isOwnRelay(true, relay, 2, 2, self));
    CHECK(!FloodPrune::isOwnRelay(false, relay, 2, 2, self));    // direct
    CHECK(!FloodPrune::isOwnRelay(true, relay, 0, 2, self));     // its own flood: empty path
    CHECK(!FloodPrune::isOwnRelay(true, earlier, 2, 2, self));   // this repeater earlier in the path

    // Same flood: type, length and bytes.
    const uint8_t a[] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t b[sizeof(a)];
    memcpy(b, a, sizeof(a));
    CHECK(FloodPrune::sameFlood(5, a, sizeof(a), 5, b, sizeof(b)));
    CHECK(!FloodPrune::sameFlood(5, a, sizeof(a), 4, b, sizeof(b)));
    CHECK(!FloodPrune::sameFlood(5, a, sizeof(a), 5, b, sizeof(b) - 1));
    b[7] ^= 1;
    CHECK(!FloodPrune::sameFlood(5, a, sizeof(a), 5, b, sizeof(b)));   // a damaged copy
  }

  if (fails == 0) {
    printf("OK\n");
  }
  return fails == 0 ? 0 : 1;
}
