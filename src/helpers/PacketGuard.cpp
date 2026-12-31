#include "PacketGuard.h"

#include <stdio.h>
#include <string.h>

// Payload types (Packet.h), written out so this file builds without the mesh headers on a host.
static const uint8_t TYPE_REQ = 0x00;
static const uint8_t TYPE_RESPONSE = 0x01;
static const uint8_t TYPE_TXT_MSG = 0x02;
static const uint8_t TYPE_GRP_TXT = 0x05;
static const uint8_t TYPE_GRP_DATA = 0x06;
static const uint8_t TYPE_ANON_REQ = 0x07;
static const uint8_t TYPE_PATH = 0x08;

static const uint16_t COUNT_MAX = 0xFFFF;

// ---- GuardTop ----------------------------------------------------------------------------------

GuardTop::GuardTop() {
  clear();
}

void GuardTop::clear() {
  memset(_hops, 0, sizeof(_hops));
}

void GuardTop::note(const uint8_t* hop, uint8_t hop_bytes) {
  if (hop == NULL || hop_bytes == 0) {
    return;   // heard from the sender itself: no relay to count against
  }
  uint8_t len = hop_bytes;
  if (len > GUARD_HOP_BYTES) {
    len = GUARD_HOP_BYTES;
  }

  GuardHop* slot = NULL;
  GuardHop* fewest = &_hops[0];
  for (int i = 0; i < GUARD_TOP; i++) {
    GuardHop* h = &_hops[i];
    if (h->len == len && memcmp(h->hop, hop, len) == 0) {
      slot = h;
      break;
    }
    if (h->n < fewest->n) {
      fewest = h;
    }
  }
  if (slot == NULL) {
    // A new hop takes an empty slot, else the one with the fewest copies.
    slot = fewest;
    memset(slot, 0, sizeof(*slot));
    memcpy(slot->hop, hop, len);
    slot->len = len;
  }
  if (slot->n < COUNT_MAX) {
    slot->n++;
  }
}

int GuardTop::format(char* out, int room) const {
  if (room <= 0) {
    return 0;
  }
  out[0] = 0;

  // Most copies first: pick the largest not yet written, GUARD_TOP times.
  bool written[GUARD_TOP] = { false };
  int used = 0;
  for (int k = 0; k < GUARD_TOP; k++) {
    int best = -1;
    for (int i = 0; i < GUARD_TOP; i++) {
      if (written[i] || _hops[i].len == 0) {
        continue;
      }
      if (best < 0 || _hops[i].n > _hops[best].n) {
        best = i;
      }
    }
    if (best < 0) {
      break;
    }
    written[best] = true;

    char item[16];
    const GuardHop& h = _hops[best];
    if (h.len == 1) {
      snprintf(item, sizeof(item), "%s%02X %u", used ? ", " : "", h.hop[0], (unsigned)h.n);
    } else {
      snprintf(item, sizeof(item), "%s%02X%02X %u", used ? ", " : "", h.hop[0], h.hop[1], (unsigned)h.n);
    }
    int item_len = (int)strlen(item);
    if (used + item_len >= room) {
      break;
    }
    memcpy(&out[used], item, item_len + 1);
    used += item_len;
  }
  return used;
}

// ---- TailGuard ---------------------------------------------------------------------------------

TailGuard::TailGuard() {
  _mode = GUARD_OFF;
  clear();
}

void TailGuard::clear() {
  memset(_keys, 0, sizeof(_keys));
  _next = 0;
  _matches = 0;
  _dropped = 0;
  _top.clear();
}

bool TailGuard::eligible(uint8_t payload_type, bool is_flood, int payload_len) {
  if (!is_flood || payload_len < TAIL_MIN_PAYLOAD) {
    return false;
  }
  switch (payload_type) {
    case TYPE_REQ:
    case TYPE_RESPONSE:
    case TYPE_TXT_MSG:
    case TYPE_GRP_TXT:
    case TYPE_GRP_DATA:
    case TYPE_ANON_REQ:
    case TYPE_PATH:
      return true;
    default:
      return false;   // ACK, advert (signed: firmware checks it), TRACE, multipart, control, raw
  }
}

void TailGuard::keyHead(uint8_t payload_type, int payload_len, uint8_t head[2]) {
  head[0] = payload_type;
  head[1] = (uint8_t)payload_len;
}

bool TailGuard::knows(const uint8_t* key) const {
  static const uint8_t EMPTY[TAIL_KEY_BYTES] = { 0 };
  if (memcmp(key, EMPTY, TAIL_KEY_BYTES) == 0) {
    return false;   // an all-zero key would match every empty slot
  }
  for (int i = 0; i < TAIL_KEYS; i++) {
    if (memcmp(_keys[i], key, TAIL_KEY_BYTES) == 0) {
      return true;
    }
  }
  return false;
}

void TailGuard::remember(const uint8_t* key) {
  if (knows(key)) {
    return;   // the original and its damaged copy share the key: keep one slot
  }
  memcpy(_keys[_next], key, TAIL_KEY_BYTES);
  _next = (_next + 1) % TAIL_KEYS;
}

void TailGuard::forget(const uint8_t* key) {
  for (int i = 0; i < TAIL_KEYS; i++) {
    if (memcmp(_keys[i], key, TAIL_KEY_BYTES) == 0) {
      memset(_keys[i], 0, TAIL_KEY_BYTES);
    }
  }
}

bool TailGuard::onMatch(const uint8_t* last_hop, uint8_t hop_bytes) {
  if (_mode == GUARD_OFF) {
    return false;
  }
  _matches++;
  _top.note(last_hop, hop_bytes);
  if (_mode != GUARD_ON) {
    return false;
  }
  _dropped++;
  return true;
}

// ---- ChannelGuard ------------------------------------------------------------------------------

ChannelGuard::ChannelGuard() {
  _mode = GUARD_OFF;
  _tags[0] = 0;
  clearChannels();
  clearCounts();
}

void ChannelGuard::clearCounts() {
  _checked = 0;
  _damaged = 0;
  _dropped = 0;
  _foreign = 0;
  _top.clear();
}

void ChannelGuard::clearChannels() {
  memset(_channels, 0, sizeof(_channels));
  _count = 0;
}

bool ChannelGuard::addChannel(const char* name, const uint8_t* secret16, uint8_t hash) {
  if (_count >= CHAN_GUARD_MAX) {
    return false;
  }
  GuardChannel* c = &_channels[_count];
  memset(c, 0, sizeof(*c));
  strncpy(c->name, name, CHAN_NAME_MAX - 1);
  memcpy(c->secret, secret16, 16);   // the other 16 stay zero, as the MAC pads a 16-byte secret
  c->hash = hash;
  _count++;
  return true;
}

int ChannelGuard::withHash(uint8_t hash, const GuardChannel** found, int max) const {
  int n = 0;
  for (int i = 0; i < _count && n < max; i++) {
    if (_channels[i].hash == hash) {
      found[n++] = &_channels[i];
    }
  }
  return n;
}

static bool tagChar(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

int ChannelGuard::setTags(const char* list, char names[][CHAN_NAME_MAX]) {
  char cleaned[CHAN_TAGS_MAX];
  char found[CHAN_GUARD_MAX - 1][CHAN_NAME_MAX];
  int n = 0;
  int used = 0;
  const char* p = list;

  while (*p) {
    while (*p == ' ' || *p == ',') {
      p++;
    }
    if (*p == 0) {
      break;
    }
    if (*p == '#') {
      p++;
    }
    char name[CHAN_NAME_MAX];
    name[0] = '#';
    int len = 1;
    while (*p && *p != ',' && *p != ' ') {
      char c = *p++;
      if (c >= 'A' && c <= 'Z') {
        c = (char)(c - 'A' + 'a');
      }
      if (!tagChar(c) || len >= CHAN_NAME_MAX - 1) {
        return -1;
      }
      name[len++] = c;
    }
    name[len] = 0;
    if (len == 1) {
      return -1;   // a lone '#'
    }
    if (n >= CHAN_GUARD_MAX - 1) {
      return -1;
    }
    // "#name" -> "name" in the cleaned list, comma-separated.
    int add = len - 1 + (n ? 1 : 0);
    if (used + add >= CHAN_TAGS_MAX) {
      return -1;
    }
    if (n) {
      cleaned[used++] = ',';
    }
    memcpy(&cleaned[used], &name[1], len - 1);
    used += len - 1;
    memcpy(found[n], name, len + 1);
    n++;
  }

  cleaned[used] = 0;
  memcpy(_tags, cleaned, used + 1);
  for (int i = 0; i < n; i++) {
    memcpy(names[i], found[i], CHAN_NAME_MAX);
  }
  return n;
}

bool ChannelGuard::readable(const uint8_t* plain, int len, uint32_t now) {
  if (len < CHAN_BLOCK || len % CHAN_BLOCK != 0) {
    return false;
  }

  uint32_t sent = (uint32_t)plain[0] | ((uint32_t)plain[1] << 8) | ((uint32_t)plain[2] << 16) | ((uint32_t)plain[3] << 24);
  if (sent < CHAN_TIME_MIN || sent > CHAN_TIME_MAX) {
    return false;
  }
  if (now >= CHAN_CLOCK_SET) {
    uint32_t apart = sent > now ? sent - now : now - sent;
    if (apart > CHAN_TIME_SLACK) {
      return false;
    }
  }
  // Flags: the text type in the upper 6 bits, plain text (0) in a group message; attempt in the lower 2.
  if ((plain[4] >> 2) != 0) {
    return false;
  }
  // The text: no control characters; a zero ends it, and only zeros (padding) may follow.
  if (plain[CHAN_TEXT_START] == 0) {
    return false;
  }
  bool ended = false;
  for (int i = CHAN_TEXT_START; i < len; i++) {
    uint8_t c = plain[i];
    if (ended) {
      if (c != 0) {
        return false;
      }
      continue;
    }
    if (c == 0) {
      ended = true;
    } else if (c < 0x20 || c == 0x7F) {
      return false;
    }
  }
  return true;
}

bool ChannelGuard::onVerdict(ChannelVerdict verdict, const uint8_t* last_hop, uint8_t hop_bytes) {
  if (_mode == GUARD_OFF || verdict == CHAN_UNKNOWN) {
    return false;
  }
  _checked++;
  if (verdict == CHAN_FOREIGN) {
    _foreign++;
    return false;
  }
  if (verdict != CHAN_DAMAGED) {
    return false;
  }
  _damaged++;
  _top.note(last_hop, hop_bytes);
  if (_mode != GUARD_ON) {
    return false;
  }
  _dropped++;
  return true;
}
