#include "PruneServer.h"

#include <string.h>

static const uint32_t MS_PER_S = 1000;
static const uint8_t HOPS_MASK = 63;
static const size_t TAG_BYTES = 4;
static const size_t ANSWER_HEADER = 5;    // version, op, status, hash size, count
static const uint8_t MAX_LIST = 16;       // FloodPrune.h PRUNE_MAX_HOPS

// True once *now* has reached *when* (millis wrap around).
static bool reached(uint32_t now, uint32_t when) {
  return (int32_t)(now - when) >= 0;
}

static uint8_t hashSizeOf(uint8_t path_len) {
  return (path_len >> 6) + 1;
}

PruneServer::PruneServer() {
  forget();
  _asked = 0;
  _answered = 0;
  _rejected = 0;
}

void PruneServer::forget() {
  _pinned = false;
  memset(_key, 0, sizeof(_key));
  _has_route = false;
  _path_len = 0;
  _route_ms = 0;
  _schedule_set = false;
  _next_ask_ms = 0;
  _misses = 0;
  _pending = false;
  _pending_tag = 0;
  _sent_ms = 0;
  _has_answer = false;
  _answer_ms = 0;
  _answer_status = 0;
  _answer_count = 0;
}

void PruneServer::restoreKey(const uint8_t* key) {
  forget();
  if (key == NULL) {
    return;
  }
  static const uint8_t NONE[PRUNE_SERVER_KEY_BYTES] = { 0 };
  if (memcmp(key, NONE, PRUNE_SERVER_KEY_BYTES) == 0) {
    return;
  }
  memcpy(_key, key, PRUNE_SERVER_KEY_BYTES);
  _pinned = true;
}

void PruneServer::scheduleIn(uint32_t now_ms, uint32_t secs) {
  _next_ask_ms = now_ms + secs * MS_PER_S;
  _schedule_set = true;
}

PruneAdvertResult PruneServer::onAdvert(const uint8_t* pub_key, uint16_t feat1, const uint8_t* path,
                                        uint8_t path_len, uint32_t now_ms) {
  PruneAdvertResult result = PRUNE_ADVERT_ROUTE;
  if (!_pinned) {
    bool marker = (feat1 & PCES_MARKER_FAMILY_MASK) == PCES_MARKER_FAMILY;
    if (!marker || (feat1 & PCES_MARKER_SERVER) == 0) {
      return PRUNE_ADVERT_IGNORED;
    }
    memcpy(_key, pub_key, PRUNE_SERVER_KEY_BYTES);
    _pinned = true;
    result = PRUNE_ADVERT_PINNED;
  } else if (memcmp(pub_key, _key, PRUNE_SERVER_KEY_BYTES) != 0) {
    return PRUNE_ADVERT_IGNORED;
  }

  size_t bytes = (size_t)(path_len & HOPS_MASK) * hashSizeOf(path_len);
  if (bytes > PRUNE_SERVER_ROUTE_MAX) {
    return result;   // can't hold this route; keep the one there is
  }
  bool shorter = !_has_route || (path_len & HOPS_MASK) <= (_path_len & HOPS_MASK);
  bool stale = _has_route && reached(now_ms, _route_ms + PRUNE_SERVER_ROUTE_KEEP_S * MS_PER_S);
  if (shorter || stale) {
    memcpy(_path, path, bytes);
    _path_len = path_len;
    _route_ms = now_ms;
    bool first_route = !_has_route;
    _has_route = true;
    if (first_route && !_schedule_set) {
      scheduleIn(now_ms, PRUNE_SERVER_FIRST_ASK_S);
    }
  }
  return result;
}

uint8_t PruneServer::routeToServer(uint8_t* out) const {
  uint8_t hops = _path_len & HOPS_MASK;
  uint8_t size = hashSizeOf(_path_len);
  for (uint8_t i = 0; i < hops; i++) {
    memcpy(&out[i * size], &_path[(hops - 1 - i) * size], size);
  }
  return _path_len;
}

bool PruneServer::due(uint32_t now_ms) const {
  if (!_pinned || !_has_route || _pending || !_schedule_set) {
    return false;
  }
  return reached(now_ms, _next_ask_ms);
}

void PruneServer::tick(uint32_t now_ms) {
  if (!_pending) {
    return;
  }
  if (!reached(now_ms, _sent_ms + PRUNE_SERVER_ANSWER_WAIT_S * MS_PER_S)) {
    return;
  }
  _pending = false;
  if (_misses < 8) {
    _misses++;
  }
  uint32_t wait = PRUNE_SERVER_RETRY_FIRST_S << (_misses - 1);
  if (wait > PRUNE_SERVER_ASK_EVERY_S) {
    wait = PRUNE_SERVER_ASK_EVERY_S;
  }
  scheduleIn(now_ms, wait);
}

size_t PruneServer::buildRequest(uint8_t* out, size_t room, uint32_t tag, uint32_t now_ms) {
  if (!_has_route) {
    return 0;
  }
  size_t path_bytes = (size_t)(_path_len & HOPS_MASK) * hashSizeOf(_path_len);
  size_t needed = TAG_BYTES + 2 + path_bytes + 2;
  if (room < needed) {
    return 0;
  }
  size_t pos = 0;
  memcpy(&out[pos], &tag, TAG_BYTES);
  pos += TAG_BYTES;
  out[pos++] = PRUNE_ANON_REQ_TYPE;
  out[pos++] = _path_len;            // the answer's route: the advert's path, as heard
  memcpy(&out[pos], _path, path_bytes);
  pos += path_bytes;
  out[pos++] = PRUNE_REQ_VERSION;
  out[pos++] = PRUNE_REQ_OP;
  _pending = true;
  _pending_tag = tag;
  _sent_ms = now_ms;
  _asked++;
  return pos;
}

void PruneServer::askSoon(uint32_t now_ms) {
  _pending = false;
  scheduleIn(now_ms, 0);
}

PruneAnswerResult PruneServer::checkAnswer(const uint8_t* plain, size_t len, uint32_t now_ms, PruneAnswer* answer) {
  if (!_pending || reached(now_ms, _sent_ms + PRUNE_SERVER_ANSWER_WAIT_S * MS_PER_S)) {
    return PRUNE_ANSWER_NOT_PENDING;
  }
  if (len < TAG_BYTES + ANSWER_HEADER) {
    return PRUNE_ANSWER_BAD_FORMAT;
  }
  uint32_t tag;
  memcpy(&tag, plain, TAG_BYTES);
  if (tag != _pending_tag) {
    return PRUNE_ANSWER_BAD_TAG;
  }
  const uint8_t* body = &plain[TAG_BYTES];
  if (body[0] != PRUNE_REQ_VERSION || body[1] != PRUNE_REQ_OP) {
    return PRUNE_ANSWER_BAD_FORMAT;
  }
  uint8_t size = body[3];
  uint8_t count = body[4];
  if (count > MAX_LIST || (count > 0 && (size < 2 || size > 3))) {
    return PRUNE_ANSWER_BAD_FORMAT;
  }
  size_t signed_len = TAG_BYTES + ANSWER_HEADER + (size_t)count * size;
  if (len < signed_len + PRUNE_SERVER_SIG_BYTES) {
    return PRUNE_ANSWER_BAD_FORMAT;
  }
  answer->status = body[2];
  answer->hash_size = size;
  answer->count = count;
  answer->hashes = &body[ANSWER_HEADER];
  answer->signature = &plain[signed_len];
  answer->signed_len = signed_len;
  return PRUNE_ANSWER_OK;
}

void PruneServer::accepted(const PruneAnswer& answer, uint32_t now_ms) {
  _pending = false;
  _misses = 0;
  _answered++;
  _has_answer = true;
  _answer_ms = now_ms;
  _answer_status = answer.status;
  _answer_count = answer.count;
  scheduleIn(now_ms, PRUNE_SERVER_ASK_EVERY_S);
}

bool PruneServer::lastAnswerAge(uint32_t now_ms, uint32_t* secs) const {
  if (!_has_answer) {
    return false;
  }
  *secs = (now_ms - _answer_ms) / MS_PER_S;
  return true;
}

uint32_t PruneServer::secondsToNext(uint32_t now_ms) const {
  if (!_schedule_set || reached(now_ms, _next_ask_ms)) {
    return 0;
  }
  return (_next_ask_ms - now_ms) / MS_PER_S;
}
