// Host test for src/helpers/PruneServer (docs/pces/flood-prune_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tps test/pces/test_pruneserver.cpp src/helpers/PruneServer.cpp && /tmp/tps
#include "PruneServer.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t S = 1000;   // ms per second

static void key(uint8_t* out, uint8_t first) {
  memset(out, 0x11, PRUNE_SERVER_KEY_BYTES);
  out[0] = first;
}

// An answer as the server sends it: tag, header, hashes, then a dummy signature (checked by the caller).
static size_t answer(uint8_t* out, uint32_t tag, uint8_t status, uint8_t size, const uint8_t* hashes, uint8_t count) {
  size_t pos = 0;
  memcpy(out, &tag, 4);
  pos = 4;
  out[pos++] = PRUNE_REQ_VERSION;
  out[pos++] = PRUNE_REQ_OP;
  out[pos++] = status;
  out[pos++] = size;
  out[pos++] = count;
  memcpy(&out[pos], hashes, (size_t)size * count);
  pos += (size_t)size * count;
  memset(&out[pos], 0x5A, PRUNE_SERVER_SIG_BYTES);
  pos += PRUNE_SERVER_SIG_BYTES;
  return pos;
}

int main() {
  PruneServer s;
  uint8_t server[32], other[32];
  key(server, 0x23);
  key(other, 0x44);
  // 2-byte path, two hops: 4BFF (next to the server), then F7C3 (next to here).
  const uint8_t path[] = {0x4B, 0xFF, 0xF7, 0xC3};
  const uint8_t path_len = (1 << 6) | 2;
  uint32_t t = 5000;

  // Adverts without the server marker are ignored; so is a marker without bit 0x0002.
  CHECK(s.onAdvert(other, 0, path, path_len, t) == PRUNE_ADVERT_IGNORED);
  CHECK(s.onAdvert(other, 0xC50C, path, path_len, t) == PRUNE_ADVERT_IGNORED);
  CHECK(s.onAdvert(other, 0x0002, path, path_len, t) == PRUNE_ADVERT_IGNORED);
  CHECK(!s.pinned());

  // The first PCES server heard is pinned, with its route; later servers are ignored.
  CHECK(s.onAdvert(server, 0xC522, path, path_len, t) == PRUNE_ADVERT_PINNED);
  CHECK(s.pinned());
  CHECK(memcmp(s.key(), server, 32) == 0);
  CHECK(s.hasRoute());
  CHECK(s.routeHops() == 2);
  CHECK(s.onAdvert(other, 0xC502, path, path_len, t) == PRUNE_ADVERT_IGNORED);
  CHECK(memcmp(s.key(), server, 32) == 0);

  // The route to the server is the advert path reversed.
  uint8_t route[PRUNE_SERVER_ROUTE_MAX];
  CHECK(s.routeToServer(route) == path_len);
  CHECK(route[0] == 0xF7 && route[1] == 0xC3 && route[2] == 0x4B && route[3] == 0xFF);

  // A longer path doesn't replace a fresh shorter one; a shorter one does at once.
  const uint8_t long_path[] = {0x01, 0x01, 0x4B, 0xFF, 0xF7, 0xC3};
  CHECK(s.onAdvert(server, 0xC502, long_path, (1 << 6) | 3, t + 10 * S) == PRUNE_ADVERT_ROUTE);
  CHECK(s.routeHops() == 2);
  const uint8_t short_path[] = {0xF7, 0xC3};
  CHECK(s.onAdvert(server, 0xC502, short_path, (1 << 6) | 1, t + 20 * S) == PRUNE_ADVERT_ROUTE);
  CHECK(s.routeHops() == 1);
  // ... and a longer one replaces it once it is ROUTE_KEEP_S old.
  s.onAdvert(server, 0xC502, path, path_len, t + 20 * S + PRUNE_SERVER_ROUTE_KEEP_S * S);
  CHECK(s.routeHops() == 2);

  // The first request FIRST_ASK_S after the route came.
  CHECK(!s.due(t + (PRUNE_SERVER_FIRST_ASK_S - 1) * S));
  uint32_t ask = t + PRUNE_SERVER_FIRST_ASK_S * S;
  CHECK(s.due(ask));

  // The request: tag, 0x1F, the answer's route (the advert path as heard), version, op.
  uint8_t req[80];
  size_t n = s.buildRequest(req, sizeof(req), 0xA1B2C3D4, ask);
  CHECK(n == 4 + 2 + 4 + 2);
  uint32_t tag;
  memcpy(&tag, req, 4);
  CHECK(tag == 0xA1B2C3D4);
  CHECK(req[4] == PRUNE_ANON_REQ_TYPE);
  CHECK(req[5] == path_len);
  CHECK(memcmp(&req[6], path, 4) == 0);
  CHECK(req[10] == PRUNE_REQ_VERSION && req[11] == PRUNE_REQ_OP);
  CHECK(s.pending());
  CHECK(!s.due(ask));
  CHECK(s.asked() == 1);
  CHECK(s.buildRequest(req, 8, 1, ask) == 0);   // no room

  // Answers: the wrong tag, bad formats, then a good one.
  uint8_t ans[160];
  PruneAnswer a;
  const uint8_t hashes[] = {0xF7, 0xC3, 0x88, 0x06};
  n = answer(ans, 0x01020304, PRUNE_STATUS_OK, 2, hashes, 2);
  CHECK(s.checkAnswer(ans, n, ask + S, &a) == PRUNE_ANSWER_BAD_TAG);
  n = answer(ans, 0xA1B2C3D4, PRUNE_STATUS_OK, 2, hashes, 2);
  CHECK(s.checkAnswer(ans, n - 1, ask + S, &a) == PRUNE_ANSWER_BAD_FORMAT);   // signature cut short
  CHECK(s.checkAnswer(ans, 8, ask + S, &a) == PRUNE_ANSWER_BAD_FORMAT);
  uint8_t bad_size[160];
  size_t bn = answer(bad_size, 0xA1B2C3D4, PRUNE_STATUS_OK, 1, hashes, 2);
  CHECK(s.checkAnswer(bad_size, bn, ask + S, &a) == PRUNE_ANSWER_BAD_FORMAT);   // 1-byte hashes
  CHECK(s.checkAnswer(ans, n, ask + S, &a) == PRUNE_ANSWER_OK);
  CHECK(a.status == PRUNE_STATUS_OK && a.count == 2 && a.hash_size == 2);
  CHECK(a.hashes[0] == 0xF7 && a.hashes[3] == 0x06);
  CHECK(a.signed_len == 4 + 5 + 4);
  CHECK(a.signature == &ans[13]);

  // A failed signature is counted and leaves the request pending; a good one schedules the next.
  s.rejected();
  CHECK(s.rejectedCount() == 1);
  CHECK(s.pending());
  s.accepted(a, ask + 2 * S);
  CHECK(!s.pending());
  CHECK(s.answered() == 1);
  uint32_t age;
  CHECK(s.lastAnswerAge(ask + 12 * S, &age) && age == 10);
  CHECK(s.lastCount() == 2);
  CHECK(!s.due(ask + 2 * S + (PRUNE_SERVER_ASK_EVERY_S - 1) * S));
  CHECK(s.due(ask + 2 * S + PRUNE_SERVER_ASK_EVERY_S * S));
  // Nothing pending: an answer now is not taken.
  CHECK(s.checkAnswer(ans, n, ask + 3 * S, &a) == PRUNE_ANSWER_NOT_PENDING);

  // A miss: retried after RETRY_FIRST_S, doubling, at most ASK_EVERY_S.
  uint32_t t2 = ask + 2 * S + PRUNE_SERVER_ASK_EVERY_S * S;
  s.buildRequest(req, sizeof(req), 7, t2);
  s.tick(t2 + (PRUNE_SERVER_ANSWER_WAIT_S - 1) * S);
  CHECK(s.pending());
  // An answer after the wait is not taken.
  n = answer(ans, 7, PRUNE_STATUS_OK, 2, hashes, 1);
  CHECK(s.checkAnswer(ans, n, t2 + PRUNE_SERVER_ANSWER_WAIT_S * S, &a) == PRUNE_ANSWER_NOT_PENDING);
  uint32_t missed = t2 + PRUNE_SERVER_ANSWER_WAIT_S * S;
  s.tick(missed);
  CHECK(!s.pending());
  CHECK(s.secondsToNext(missed) == PRUNE_SERVER_RETRY_FIRST_S);
  s.buildRequest(req, sizeof(req), 8, missed + PRUNE_SERVER_RETRY_FIRST_S * S);
  uint32_t missed2 = missed + PRUNE_SERVER_RETRY_FIRST_S * S + PRUNE_SERVER_ANSWER_WAIT_S * S;
  s.tick(missed2);
  CHECK(s.secondsToNext(missed2) == 2 * PRUNE_SERVER_RETRY_FIRST_S);
  for (int i = 0; i < 6; i++) {
    uint32_t at = missed2 + 100000000UL * (i + 1);
    s.buildRequest(req, sizeof(req), 9 + i, at);
    s.tick(at + PRUNE_SERVER_ANSWER_WAIT_S * S);
  }
  CHECK(s.secondsToNext(missed2 + 600000000UL + PRUNE_SERVER_ANSWER_WAIT_S * S) == PRUNE_SERVER_ASK_EVERY_S);

  // askSoon: due at once.
  s.askSoon(1000);
  CHECK(s.due(1000));

  // Restored from storage: pinned, no route until its next advert, which schedules the first ask.
  PruneServer r;
  r.restoreKey(server);
  CHECK(r.pinned());
  CHECK(!r.hasRoute());
  CHECK(!r.due(0));
  CHECK(r.onAdvert(other, 0xC502, path, path_len, 100) == PRUNE_ADVERT_IGNORED);
  CHECK(r.onAdvert(server, 0xC502, path, path_len, 100) == PRUNE_ADVERT_ROUTE);
  CHECK(r.due(100 + PRUNE_SERVER_FIRST_ASK_S * S));
  uint8_t zero[32] = {0};
  r.restoreKey(zero);
  CHECK(!r.pinned());
  r.restoreKey(server);
  r.forget();
  CHECK(!r.pinned());

  // A route too long to hold is not kept (the pin still is).
  PruneServer big;
  uint8_t huge[3 * 63];
  memset(huge, 1, sizeof(huge));
  CHECK(big.onAdvert(server, 0xC502, huge, (2 << 6) | 63, 0) == PRUNE_ADVERT_PINNED);
  CHECK(!big.hasRoute());

  // Millis wrap: a request sent just before the wrap times out after it.
  PruneServer w;
  const uint32_t before_wrap = 0xFFFFF000UL;
  w.onAdvert(server, 0xC502, path, path_len, before_wrap);
  w.askSoon(before_wrap);
  w.buildRequest(req, sizeof(req), 1, before_wrap);
  w.tick((uint32_t)(before_wrap + (PRUNE_SERVER_ANSWER_WAIT_S - 1) * S));   // wraps past zero
  CHECK(w.pending());
  w.tick((uint32_t)(before_wrap + PRUNE_SERVER_ANSWER_WAIT_S * S));
  CHECK(!w.pending());

  if (fails == 0) {
    printf("OK\n");
  }
  return fails == 0 ? 0 : 1;
}
