#pragma once

// The PCES server a repeater asks for its flood pruning list (FloodPrune.h), while `prune` is on.
//
// Pinning: the first advert heard, with a valid signature, that carries the PCES server marker
// (feature 1 0xC5xx with bit 0x0002) pins that server's full public key. From then on only its
// adverts count and only its answers are taken. `prune.server.clear` forgets it.
//
// Route: from the pinned server's latest advert heard as a flood. Its path, as heard, is the route
// from the server to here; reversed, the route from here to the server. A shorter path replaces a
// longer one at once; a longer one only once the shorter is older than ROUTE_KEEP_S.
//
// Asking: an anonymous request of sub-type 0x1F to the server, sent direct along that route (never
// flooded), carrying the route for the answer:
//   [tag 4][0x1F][reply path length byte][reply path][version 1][op 0x06]
// The answer (a RESPONSE, after decryption):
//   [tag 4][version 1][op 0x06][status][hash size][count][count x hash size bytes][signature 64]
// The signature is the server's Ed25519 signature over this repeater's public key followed by the
// answer from its tag up to the signature, so it holds for this repeater and this request only.
// Status 0 is a list (count may be 0); anything else means no list.
//
// Schedule: the first request FIRST_ASK_S after pinning (or after a reboot with a pinned server and a
// route), then every ASK_EVERY_S after an answer. An answer not in within ANSWER_WAIT_S counts as
// missed: the next try after RETRY_FIRST_S, doubled per miss up to ASK_EVERY_S.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_pruneserver.cpp). The
// caller checks the signature (Identity::verify) and applies the list.

#include <stdint.h>
#include <stddef.h>

#define PRUNE_SERVER_KEY_BYTES      32
#define PRUNE_SERVER_SIG_BYTES      64
#define PRUNE_SERVER_ROUTE_MAX      64       // path bytes
#define PRUNE_SERVER_FIRST_ASK_S    120
#define PRUNE_SERVER_ASK_EVERY_S    (12UL * 3600UL)
#define PRUNE_SERVER_RETRY_FIRST_S  3600UL
#define PRUNE_SERVER_ANSWER_WAIT_S  120
#define PRUNE_SERVER_ROUTE_KEEP_S   (6UL * 3600UL)

#define PCES_MARKER_FAMILY_MASK     0xFF00
#define PCES_MARKER_FAMILY          0xC500
#define PCES_MARKER_SERVER          0x0002   // a PCES server (PCES_protocol_spec.md)

#define PRUNE_ANON_REQ_TYPE         0x1F     // below 0x20: from 0x20 up the byte reads as a login password
#define PRUNE_REQ_VERSION           1
#define PRUNE_REQ_OP                0x06
#define PRUNE_STATUS_OK             0

enum PruneAdvertResult {
  PRUNE_ADVERT_IGNORED = 0,
  PRUNE_ADVERT_PINNED,     // a server pinned now (save its key)
  PRUNE_ADVERT_ROUTE,      // the pinned server's advert: route noted
};

enum PruneAnswerResult {
  PRUNE_ANSWER_OK = 0,        // well formed and for the request pending: check the signature next
  PRUNE_ANSWER_NOT_PENDING,   // nothing asked, or asked too long ago
  PRUNE_ANSWER_BAD_TAG,
  PRUNE_ANSWER_BAD_FORMAT,
};

struct PruneAnswer {
  uint8_t status;
  uint8_t hash_size;
  uint8_t count;
  const uint8_t* hashes;      // count x hash_size bytes, inside the answer
  const uint8_t* signature;   // PRUNE_SERVER_SIG_BYTES, inside the answer
  size_t signed_len;          // answer bytes covered by the signature, from its tag
};

class PruneServer {
  bool _pinned;
  uint8_t _key[PRUNE_SERVER_KEY_BYTES];
  bool _has_route;
  uint8_t _path[PRUNE_SERVER_ROUTE_MAX];   // as heard in the advert: from the server to here
  uint8_t _path_len;                       // encoded: hash size - 1 in the top 2 bits, hops in the low 6
  uint32_t _route_ms;
  bool _schedule_set;
  uint32_t _next_ask_ms;
  uint8_t _misses;
  bool _pending;
  uint32_t _pending_tag;
  uint32_t _sent_ms;
  uint32_t _asked;
  uint32_t _answered;
  uint32_t _rejected;
  bool _has_answer;
  uint32_t _answer_ms;
  uint8_t _answer_status;
  uint8_t _answer_count;

  void scheduleIn(uint32_t now_ms, uint32_t secs);

public:
  PruneServer();

  // The pinned key, restored from storage (NULL or all zero: none). Keeps no route.
  void restoreKey(const uint8_t* key);
  void forget();             // no server, no route, nothing pending
  bool pinned() const { return _pinned; }
  const uint8_t* key() const { return _key; }

  // A flood advert whose signature checked out: its key, feature 1 and path as received.
  PruneAdvertResult onAdvert(const uint8_t* pub_key, uint16_t feat1, const uint8_t* path, uint8_t path_len,
                             uint32_t now_ms);
  bool hasRoute() const { return _has_route; }
  uint8_t routeHops() const { return _path_len & 63; }
  // The route from here to the server (the advert path reversed) into *out* (PRUNE_SERVER_ROUTE_MAX
  // bytes). -> its encoded path length.
  uint8_t routeToServer(uint8_t* out) const;

  // Whether to ask now (pinned, a route, nothing pending, its time come). Call tick() first.
  bool due(uint32_t now_ms) const;
  // Times out a request whose answer is overdue (a miss).
  void tick(uint32_t now_ms);
  // The request's plaintext for *tag*, marked pending. -> bytes written, 0 without a route or room.
  size_t buildRequest(uint8_t* out, size_t room, uint32_t tag, uint32_t now_ms);
  // Ask again soon (prune.server.ask, or `prune` switched on).
  void askSoon(uint32_t now_ms);

  // A decrypted answer from the pinned server (*plain*, *len* bytes with padding).
  PruneAnswerResult checkAnswer(const uint8_t* plain, size_t len, uint32_t now_ms, PruneAnswer* answer);
  // After checkAnswer: the signature held and the answer was used (applied or not).
  void accepted(const PruneAnswer& answer, uint32_t now_ms);
  // After checkAnswer: the signature failed. Counted; the request stays pending until it times out.
  void rejected() { _rejected++; }

  uint32_t asked() const { return _asked; }
  uint32_t answered() const { return _answered; }
  uint32_t rejectedCount() const { return _rejected; }
  bool pending() const { return _pending; }
  // Seconds since the last accepted answer; false when none yet.
  bool lastAnswerAge(uint32_t now_ms, uint32_t* secs) const;
  uint8_t lastStatus() const { return _answer_status; }
  uint8_t lastCount() const { return _answer_count; }
  // Seconds until the next request; 0 when due or not scheduled.
  uint32_t secondsToNext(uint32_t now_ms) const;
};
