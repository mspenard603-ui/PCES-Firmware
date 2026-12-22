// Host test for src/helpers/AirtimeReserve (pces.reserve, docs/pces/airtime-reserve_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tr test/pces/test_reserve.cpp src/helpers/AirtimeReserve.cpp && /tmp/tr
#include "AirtimeReserve.h"
#include <stdio.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const float AF_DEFAULT = 1.0f;   // MeshCore's default: 50 % duty, 30 s per minute
static const float AF_10_PCT = 9.0f;    // 10 % duty, 6 s per minute
static const uint32_t PACKET_MS = 500;

// Walks the clock in one-second steps, adding tx and rx airtime per second.
struct Clock {
  uint32_t now = 1000000;
  uint32_t tx = 0;
  uint32_t rx = 0;
  void run(AirtimeReserve& r, int seconds, uint32_t tx_per_s, uint32_t rx_per_s) {
    for (int s = 0; s < seconds; s++) {
      now += 1000;
      tx += tx_per_s;
      rx += rx_per_s;
      r.update(now, tx, rx);
    }
  }
};

int main() {
  // The first update is a baseline: airtime before it is not counted.
  {
    AirtimeReserve r;
    r.update(5000, 123456, 654321);
    CHECK(r.txUsed() == 0);
    CHECK(r.channelUsed() == 0);
  }

  // Allowance follows the airtime factor.
  CHECK(AirtimeReserve::txAllowance(AF_DEFAULT) == 30000);
  CHECK(AirtimeReserve::txAllowance(AF_10_PCT) == 6000);
  CHECK(AirtimeReserve::txAllowance(0.0f) == 60000);

  // Reserve 0 never drops, whatever the load.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 55, 900, 100);
    CHECK(r.checkUnscoped(0, AF_10_PCT, PACKET_MS) == RESERVE_PASS);
    CHECK(r.n_fwd_unscoped == 1);
  }

  // Own TX at a 10 % duty cycle: 6000 ms per window, 40 % reserve = 2400 ms kept free.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 30, 100, 0);   // 3000 ms sent: 3000 left, 2400 + 500 needed -> passes
    CHECK(r.txUsed() == 3000);
    CHECK(r.checkUnscoped(40, AF_10_PCT, PACKET_MS) == RESERVE_PASS);
    c.run(r, 2, 100, 0);    // 3200 ms sent: 2800 left < 2900 -> dropped
    CHECK(r.checkUnscoped(40, AF_10_PCT, PACKET_MS) == RESERVE_DROP_TX);
    CHECK(r.n_drop_tx == 1);
    CHECK(r.saved_ms == PACKET_MS);
    // The same load at af 1 (30 s allowance) is far from its reserve.
    CHECK(r.checkUnscoped(40, AF_DEFAULT, PACKET_MS) == RESERVE_PASS);
  }

  // Channel: at af 1 own TX is light, but the channel is busy with other nodes' packets.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    // 55 s (the window holds the last 50 to 60 s): 2750 ms TX + 13750 ms RX = 16500 ms.
    c.run(r, 55, 50, 250);
    CHECK(r.channelUsed() == 16500);
    // 80 % reserve: 48000 kept free, 43500 left -> dropped on the channel, not on own TX.
    CHECK(r.checkUnscoped(80, AF_DEFAULT, PACKET_MS) == RESERVE_DROP_CHANNEL);
    CHECK(r.n_drop_channel == 1);
    // clear stats: the counters go back to zero, the window keeps its airtime and the same decision.
    r.clearCounters();
    CHECK(r.n_drop_channel == 0);
    CHECK(r.saved_ms == 0);
    CHECK(r.channelUsed() == 16500);
    CHECK(r.checkUnscoped(80, AF_DEFAULT, PACKET_MS) == RESERVE_DROP_CHANNEL);
    CHECK(r.n_drop_channel == 1);
    // 60 % reserve: 36000 kept free, 43500 left -> passes.
    CHECK(r.checkUnscoped(60, AF_DEFAULT, PACKET_MS) == RESERVE_PASS);
  }

  // 100 % drops every unscoped flood, even on an idle node.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 5, 0, 0);
    CHECK(r.checkUnscoped(100, AF_DEFAULT, PACKET_MS) != RESERVE_PASS);
    CHECK(r.checkUnscoped(200, AF_DEFAULT, PACKET_MS) != RESERVE_PASS);   // clamped to 100
  }

  // Sliding window: load older than a minute falls out, 10 s at a time.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 10, 300, 0);   // a 3000 ms burst
    CHECK(r.txUsed() == 3000);
    c.run(r, 45, 0, 0);
    CHECK(r.txUsed() == 3000);   // still in the window
    c.run(r, 20, 0, 0);
    CHECK(r.txUsed() == 0);      // gone after 50 to 60 s more
  }

  // A long gap empties the window instead of piling old airtime into one slot.
  {
    AirtimeReserve r;
    Clock c;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 20, 200, 200);
    c.now += 600000;   // ten minutes without an update, no airtime meanwhile
    r.update(c.now, c.tx, c.rx);
    CHECK(r.txUsed() == 0);
    CHECK(r.channelUsed() == 0);
  }

  // The firmware's counters may wrap: only differences count.
  {
    AirtimeReserve r;
    Clock c;
    c.tx = 0xFFFFFF00u;
    r.update(c.now, c.tx, c.rx);
    c.run(r, 2, 200, 0);   // crosses the wrap
    CHECK(r.txUsed() == 400);
  }

  // Scoped floods are only counted.
  {
    AirtimeReserve r;
    r.countScoped();
    r.countScoped();
    CHECK(r.n_fwd_scoped == 2);
  }

  if (fails == 0) {
    printf("test_reserve: all passed\n");
    return 0;
  }
  return 1;
}
