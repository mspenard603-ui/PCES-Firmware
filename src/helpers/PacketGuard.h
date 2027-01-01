#pragma once

// Packet guard: floods damaged on the air are not relayed. Two checks, each off, count or on
// (phycrcfix.tail, phycrcfix.chan); off by default.
//
// The damage (MeshCore issue #4040): one or two flipped bits in the last one or two payload bytes,
// which the LoRa payload CRC lets through because those bytes are XORed into it. The damaged copy
// has a new packet hash, so every repeater relays it as a new flood: on one New England station's
// log (2026-12-31) 8 % of the distinct floods in a week were such copies, heard a median 6.5 s
// after the original, with twice its hops and mostly a loop in their path.
//
// Tail guard: a second seen-table, keyed on the payload type, length and every payload byte but
// the last two. A flood that misses the stock check but matches here is a damaged copy of a flood
// already seen (or the original, when the damaged copy came first). Only encrypted types of at
// least TAIL_MIN_PAYLOAD bytes are keyed, where two different packets can't agree in all but two
// bytes. The caller computes the key (SHA-256, not available on a host) and passes it in.
//
// Channel check: a group text on a channel whose key this repeater knows (Public, and the hashtag
// channels set with phycrcfix.chan.tags) whose MAC fails is damaged, provided its earlier AES blocks
// decrypt to believable text. MeshCore encrypts with AES-128-ECB, block by block, so damage in the
// last block leaves the others readable; a packet of another channel that shares the 1-byte channel
// hash decrypts to noise instead, and is left alone. The caller does the MAC and decryption.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_packetguard.cpp).
// Proposal and the data behind it: docs/pces/packet-guard_protocol_spec.md.

#include <stdint.h>
#include <stddef.h>

enum GuardMode : uint8_t {
  GUARD_OFF = 0,     // not checked
  GUARD_COUNT = 1,   // checked and counted, nothing dropped
  GUARD_ON = 2,      // checked, counted and dropped
};

#define TAIL_KEY_BYTES      8      // the key kept for each flood (of a SHA-256)
#define TAIL_KEYS           160    // as many floods as the stock seen-table keeps (MAX_PACKET_HASHES)
#define TAIL_IGNORED_BYTES  2      // the payload bytes the key leaves out: the ones the CRC misses
#define TAIL_MIN_PAYLOAD    16     // shorter payloads aren't keyed (ACKs are 4 bytes)
#define GUARD_TOP           8      // last hops kept with the counts of damaged copies they brought
#define GUARD_HOP_BYTES     2      // a last hop is kept by its first 2 bytes (fewer when shorter)

#define CHAN_GUARD_MAX      8      // Public plus 7 hashtag channels
#define CHAN_NAME_MAX       24     // "#name", with its terminating zero
#define CHAN_SECRET_BYTES   32     // a channel secret as the MAC uses it: 16 bytes, zero-padded to 32
#define CHAN_TAGS_MAX       120    // the longest phycrcfix.chan.tags list kept
#define CHAN_BLOCK          16     // AES block
#define CHAN_TEXT_START     5      // group text plaintext: timestamp (4), flags (1), then "sender: text"
#define CHAN_TIME_MIN       1600000000UL   // 2020-09: an earlier timestamp isn't a real message
#define CHAN_TIME_MAX       2500000000UL   // 2049
#define CHAN_TIME_SLACK     (366UL * 86400UL)   // with this repeater's clock set: at most a year off
// This repeater's clock counts as set from 2026-01-01 on. A reboot without a clock source sets it to
// MeshCore's default date in 2024, which would put every real message more than a year away.
#define CHAN_CLOCK_SET      1767225600UL

struct GuardHop {
  uint8_t hop[GUARD_HOP_BYTES];
  uint8_t len;       // bytes of hop used (1 or 2); 0: slot empty
  uint16_t n;        // damaged copies it brought, saturating
};

// The last hops that brought damaged copies, most first. Shared by both checks.
class GuardTop {
  GuardHop _hops[GUARD_TOP];
public:
  GuardTop();
  void clear();
  void note(const uint8_t* hop, uint8_t hop_bytes);
  // "F7C3 12, 2F2B 5" into *out* (at most *room* bytes with the zero); the length written.
  int format(char* out, int room) const;
};

class TailGuard {
  uint8_t _keys[TAIL_KEYS][TAIL_KEY_BYTES];
  int _next;
  GuardMode _mode;
  uint32_t _matches;    // floods that missed the stock check and matched a key here
  uint32_t _dropped;    // of those, not relayed (mode on)
  GuardTop _top;

public:
  TailGuard();
  void clear();          // forgets the keys and the counts; keeps the mode

  void setMode(GuardMode mode) { _mode = mode; }
  GuardMode mode() const { return _mode; }
  uint32_t matches() const { return _matches; }
  uint32_t dropped() const { return _dropped; }
  const GuardTop& top() const { return _top; }

  // Whether a packet is keyed: a flood of an encrypted type, TAIL_MIN_PAYLOAD bytes or longer.
  static bool eligible(uint8_t payload_type, bool is_flood, int payload_len);
  // The bytes the key covers: type, length, then the payload less its last TAIL_IGNORED_BYTES.
  // Writes 2 bytes into *head*; the payload part is payload[0 .. keyedLength(payload_len)).
  static void keyHead(uint8_t payload_type, int payload_len, uint8_t head[2]);
  static int keyedLength(int payload_len) { return payload_len - TAIL_IGNORED_BYTES; }

  bool knows(const uint8_t* key) const;
  void remember(const uint8_t* key);
  void forget(const uint8_t* key);

  // A flood that missed the stock check matched a key: counted against its last hop. True when it
  // is to be treated as seen (mode on).
  bool onMatch(const uint8_t* last_hop, uint8_t hop_bytes);
};

struct GuardChannel {
  char name[CHAN_NAME_MAX];
  uint8_t secret[CHAN_SECRET_BYTES];
  uint8_t hash;          // the channel hash byte group packets start with
};

enum ChannelVerdict : uint8_t {
  CHAN_UNKNOWN = 0,      // no channel here has this hash: not checked
  CHAN_GOOD = 1,         // the MAC is right for one of them
  CHAN_DAMAGED = 2,      // the MAC fails, but the text reads: a damaged copy
  CHAN_FOREIGN = 3,      // the MAC fails and the text is noise: another channel with the same hash
};

class ChannelGuard {
  GuardChannel _channels[CHAN_GUARD_MAX];
  int _count;
  char _tags[CHAN_TAGS_MAX];
  GuardMode _mode;
  uint32_t _checked, _damaged, _dropped, _foreign;
  GuardTop _top;

public:
  ChannelGuard();
  void clearCounts();

  void setMode(GuardMode mode) { _mode = mode; }
  GuardMode mode() const { return _mode; }
  uint32_t checked() const { return _checked; }
  uint32_t damaged() const { return _damaged; }
  uint32_t dropped() const { return _dropped; }
  uint32_t foreign() const { return _foreign; }
  const GuardTop& top() const { return _top; }

  // The channels: the caller derives each secret and hash (SHA-256) and adds them, Public first.
  void clearChannels();
  bool addChannel(const char* name, const uint8_t* secret16, uint8_t hash);
  int count() const { return _count; }
  const GuardChannel& channel(int i) const { return _channels[i]; }
  // The channels with this hash, at most *max*, into *found*; how many.
  int withHash(uint8_t hash, const GuardChannel** found, int max) const;

  // The hashtag list as set ("test,nhmesh"), kept for phycrcfix.chan.tags and the preferences file.
  const char* tags() const { return _tags; }
  // Splits "test, #nhmesh,ma-mesh" into "#test", "#nhmesh", "#ma-mesh" (lower case; letters, digits
  // and '-' only, as MeshCore's hashtag channels). Stores the cleaned list; the number of names, or
  // -1 if one is invalid or there are more than CHAN_GUARD_MAX - 1 (nothing is changed then).
  int setTags(const char* list, char names[][CHAN_NAME_MAX]);

  // Whether decrypted group text reads as a message: *plain* holds the blocks before the last
  // (*len*, a multiple of CHAN_BLOCK, at least one block). *now*: this repeater's clock (seconds),
  // used only when it is set (CHAN_CLOCK_SET or later).
  static bool readable(const uint8_t* plain, int len, uint32_t now);

  // Records a verdict for a group text flood (counts and the last hop). True when it is to be
  // dropped (damaged, mode on).
  bool onVerdict(ChannelVerdict verdict, const uint8_t* last_hop, uint8_t hop_bytes);
};
