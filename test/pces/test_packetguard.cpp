// Host test for src/helpers/PacketGuard (docs/pces/packet-guard_protocol_spec.md).
//   g++ -std=c++17 -I src/helpers -o /tmp/tp test/pces/test_packetguard.cpp src/helpers/PacketGuard.cpp && /tmp/tp
#include "PacketGuard.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t NOW = 1798675200;   // 2026-12-31

// Group text plaintext: timestamp (LE), flags, then text, padded with zeros to whole blocks.
static int groupText(uint8_t* out, uint32_t sent, uint8_t flags, const char* text, int blocks) {
  memset(out, 0, blocks * CHAN_BLOCK);
  out[0] = sent & 0xFF;
  out[1] = (sent >> 8) & 0xFF;
  out[2] = (sent >> 16) & 0xFF;
  out[3] = sent >> 24;
  out[4] = flags;
  memcpy(&out[CHAN_TEXT_START], text, strlen(text));
  return blocks * CHAN_BLOCK;
}

static void testEligible() {
  // Encrypted flood types of 16 bytes or more are keyed.
  CHECK(TailGuard::eligible(0x05, true, 52));    // GRP_TXT
  CHECK(TailGuard::eligible(0x02, true, 36));    // TXT_MSG
  CHECK(TailGuard::eligible(0x00, true, 20));    // REQ
  CHECK(TailGuard::eligible(0x08, true, 16));    // PATH, at the limit
  CHECK(TailGuard::eligible(0x07, true, 51));    // ANON_REQ
  // Not keyed: direct, short, ACK, advert, TRACE, control.
  CHECK(!TailGuard::eligible(0x05, false, 52));
  CHECK(!TailGuard::eligible(0x00, true, 15));
  CHECK(!TailGuard::eligible(0x03, true, 16));
  CHECK(!TailGuard::eligible(0x04, true, 110));
  CHECK(!TailGuard::eligible(0x09, true, 20));
  CHECK(!TailGuard::eligible(0x0B, true, 20));

  uint8_t head[2];
  TailGuard::keyHead(0x05, 52, head);
  CHECK(head[0] == 0x05);
  CHECK(head[1] == 52);
  CHECK(TailGuard::keyedLength(52) == 50);
}

static void testTailGuard() {
  TailGuard g;
  uint8_t a[TAIL_KEY_BYTES] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  uint8_t b[TAIL_KEY_BYTES] = { 9, 9, 9, 9, 9, 9, 9, 9 };
  uint8_t zero[TAIL_KEY_BYTES] = { 0 };
  const uint8_t hop2[2] = { 0xF7, 0xC3 };
  const uint8_t hop1[1] = { 0x2F };

  // Off: nothing is counted or dropped.
  CHECK(g.mode() == GUARD_OFF);
  CHECK(!g.onMatch(hop2, 2));
  CHECK(g.matches() == 0);

  g.remember(a);
  CHECK(g.knows(a));
  CHECK(!g.knows(b));
  CHECK(!g.knows(zero));   // empty slots never match

  // Count: counted, not dropped.
  g.setMode(GUARD_COUNT);
  CHECK(!g.onMatch(hop2, 2));
  CHECK(g.matches() == 1);
  CHECK(g.dropped() == 0);

  // On: counted and dropped; the last hops are tallied.
  g.setMode(GUARD_ON);
  CHECK(g.onMatch(hop2, 2));
  CHECK(g.onMatch(hop2, 2));
  CHECK(g.onMatch(hop1, 1));
  CHECK(g.onMatch(NULL, 0));   // heard from the sender: counted, no hop
  CHECK(g.matches() == 5);
  CHECK(g.dropped() == 4);
  char text[80];
  g.top().format(text, sizeof(text));
  CHECK(strcmp(text, "F7C3 3, 2F 1") == 0);

  // Forget lets a key go; remembering twice keeps one slot.
  g.remember(a);
  g.forget(a);
  CHECK(!g.knows(a));

  // The ring keeps the newest TAIL_KEYS keys.
  for (int i = 0; i < TAIL_KEYS; i++) {
    uint8_t k[TAIL_KEY_BYTES] = { 0xAA, (uint8_t)i, (uint8_t)(i >> 8), 1, 1, 1, 1, 1 };
    g.remember(k);
  }
  g.remember(b);   // pushes out the oldest
  uint8_t first[TAIL_KEY_BYTES] = { 0xAA, 0, 0, 1, 1, 1, 1, 1 };
  uint8_t second[TAIL_KEY_BYTES] = { 0xAA, 1, 0, 1, 1, 1, 1, 1 };
  CHECK(!g.knows(first));
  CHECK(g.knows(second));
  CHECK(g.knows(b));

  // Clear: keys and counts go, the mode stays.
  g.clear();
  CHECK(!g.knows(b));
  CHECK(g.matches() == 0);
  CHECK(g.mode() == GUARD_ON);
}

static void testTopKeepsTheBusiest() {
  GuardTop top;
  // More hops than slots: a new hop takes the place of the one with the fewest copies.
  for (int i = 0; i < GUARD_TOP; i++) {
    uint8_t hop[2] = { (uint8_t)(0x10 + i), 0x00 };
    for (int k = 0; k <= i; k++) {
      top.note(hop, 2);
    }
  }
  uint8_t fresh[2] = { 0x99, 0x01 };
  top.note(fresh, 2);
  char text[120];
  top.format(text, sizeof(text));
  CHECK(strncmp(text, "1700 8, 1600 7", 14) == 0);
  CHECK(strstr(text, "1000") == NULL);   // the 1-copy hop gave way
  CHECK(strstr(text, "9901 1") != NULL);

  // A short buffer gets whole items only.
  char small[12];
  top.format(small, sizeof(small));
  CHECK(strcmp(small, "1700 8") == 0);
}

static void testTags() {
  ChannelGuard g;
  char names[CHAN_GUARD_MAX - 1][CHAN_NAME_MAX];

  CHECK(g.setTags("test, #NHmesh,ma-mesh", names) == 3);
  CHECK(strcmp(names[0], "#test") == 0);
  CHECK(strcmp(names[1], "#nhmesh") == 0);
  CHECK(strcmp(names[2], "#ma-mesh") == 0);
  CHECK(strcmp(g.tags(), "test,nhmesh,ma-mesh") == 0);

  // Invalid names and too many leave the list as it was.
  CHECK(g.setTags("bad_name", names) == -1);
  CHECK(g.setTags("a,b,c,d,e,f,g,h", names) == -1);
  CHECK(g.setTags("#", names) == -1);
  CHECK(strcmp(g.tags(), "test,nhmesh,ma-mesh") == 0);

  CHECK(g.setTags("a,b,c,d,e,f,g", names) == 7);
  CHECK(g.setTags("", names) == 0);
  CHECK(strcmp(g.tags(), "") == 0);
}

static void testChannels() {
  ChannelGuard g;
  uint8_t secret[16] = { 0x8b, 0x33 };
  CHECK(g.addChannel("Public", secret, 0x11));
  CHECK(g.addChannel("#test", secret, 0xD9));
  CHECK(g.addChannel("#other", secret, 0x11));   // shares Public's hash
  const GuardChannel* found[CHAN_GUARD_MAX];
  CHECK(g.withHash(0x11, found, CHAN_GUARD_MAX) == 2);
  CHECK(strcmp(found[0]->name, "Public") == 0);
  CHECK(found[0]->secret[16] == 0);   // zero-padded to 32 for the MAC
  CHECK(g.withHash(0x42, found, CHAN_GUARD_MAX) == 0);
  for (int i = 3; i < CHAN_GUARD_MAX; i++) {
    CHECK(g.addChannel("#x", secret, 1));
  }
  CHECK(!g.addChannel("#full", secret, 1));
}

static void testReadable() {
  uint8_t p[64];
  int len;

  len = groupText(p, NOW - 30, 0, "NH-MANCH: hello there everyone", 2);
  CHECK(ChannelGuard::readable(p, len, NOW));
  // The repeater's clock not set, or back at MeshCore's default 2024 date after a reboot: the
  // timestamp's range is all that is checked.
  CHECK(ChannelGuard::readable(p, len, 1715000000));
  CHECK(ChannelGuard::readable(p, len, 0));
  // UTF-8 (an emoji in the name) reads.
  len = groupText(p, NOW, 1, "\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8" "FCT: hi all of you", 2);
  CHECK(ChannelGuard::readable(p, len, NOW));

  // Too far from this repeater's clock, or out of range.
  len = groupText(p, NOW - 400UL * 86400UL, 0, "someone: old message here", 2);
  CHECK(!ChannelGuard::readable(p, len, NOW));
  CHECK(ChannelGuard::readable(p, len, 0));
  len = groupText(p, 1000, 0, "someone: from 1970 here ok", 2);
  CHECK(!ChannelGuard::readable(p, len, 0));
  // Flags of another text type.
  len = groupText(p, NOW, 0x08, "someone: signed text here", 2);
  CHECK(!ChannelGuard::readable(p, len, NOW));
  // A control character, an empty text, or text after the end.
  len = groupText(p, NOW, 0, "someone:\x01 bad byte inside", 2);
  CHECK(!ChannelGuard::readable(p, len, NOW));
  len = groupText(p, NOW, 0, "", 2);
  CHECK(!ChannelGuard::readable(p, len, NOW));
  len = groupText(p, NOW, 0, "short", 2);
  p[20] = 'x';
  CHECK(!ChannelGuard::readable(p, len, NOW));
  // Not whole blocks.
  CHECK(!ChannelGuard::readable(p, 15, NOW));
  CHECK(!ChannelGuard::readable(p, 20, NOW));

  // Noise (another channel's packet decrypted with the wrong key) almost never reads. The bytes are
  // from a fixed generator, so the count is the same every run.
  uint32_t x = 12345;
  int passed = 0;
  const int TRIES = 200000;
  for (int t = 0; t < TRIES; t++) {
    for (int i = 0; i < 32; i++) {
      x = x * 1664525u + 1013904223u;
      p[i] = x >> 24;
    }
    if (ChannelGuard::readable(p, 32, NOW)) {
      passed++;
    }
  }
  printf("noise read as text: %d of %d (2 blocks, clock set)\n", passed, TRIES);
  CHECK(passed <= 2);
}

static void testVerdicts() {
  ChannelGuard g;
  const uint8_t hop[2] = { 0x2F, 0x2B };

  CHECK(!g.onVerdict(CHAN_DAMAGED, hop, 2));   // off: nothing counted
  CHECK(g.checked() == 0);

  g.setMode(GUARD_COUNT);
  CHECK(!g.onVerdict(CHAN_UNKNOWN, hop, 2));
  CHECK(!g.onVerdict(CHAN_GOOD, hop, 2));
  CHECK(!g.onVerdict(CHAN_FOREIGN, hop, 2));
  CHECK(!g.onVerdict(CHAN_DAMAGED, hop, 2));
  CHECK(g.checked() == 3);
  CHECK(g.foreign() == 1);
  CHECK(g.damaged() == 1);
  CHECK(g.dropped() == 0);

  g.setMode(GUARD_ON);
  CHECK(g.onVerdict(CHAN_DAMAGED, hop, 2));
  CHECK(!g.onVerdict(CHAN_GOOD, hop, 2));
  CHECK(!g.onVerdict(CHAN_FOREIGN, hop, 2));
  CHECK(g.dropped() == 1);
  CHECK(g.damaged() == 2);
  char text[40];
  g.top().format(text, sizeof(text));
  CHECK(strcmp(text, "2F2B 2") == 0);

  g.clearCounts();
  CHECK(g.checked() == 0);
  CHECK(g.mode() == GUARD_ON);
}

int main() {
  testEligible();
  testTailGuard();
  testTopKeepsTheBusiest();
  testTags();
  testChannels();
  testReadable();
  testVerdicts();
  if (fails) {
    printf("%d failed\n", fails);
    return 1;
  }
  printf("OK\n");
  return 0;
}
