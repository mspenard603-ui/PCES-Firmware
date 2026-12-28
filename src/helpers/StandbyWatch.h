#pragma once

// Standby repeater (pces.standby): a backup that relays floods only when its primary fails. Off by
// default. The standby watches one primary, by its public key, from what it hears; nothing is sent.
//
// Signals:
// - relay ratio: of the floods heard, the share the primary is heard relaying within a window,
//   against the primary's own baseline (learned while it is healthy): failing when so few were relayed
//   that a primary relaying at ratio x its baseline would do that badly less than STANDBY_FAIL_P of the time;
// - link margin: the primary's SNR mean - sd over the SF's decode limit (from link stats);
// - advert silence: no new signed advert from the primary for a set time (off by default). Only
//   adverts heard directly count, and only from the primary's full key once it is pinned: given in full
//   with the setting, or else taken from the first matching advert heard directly (see onAdvert).
// The standby starts active (fails open) and stands down only once the primary has been proven
// healthy for a while; it takes over again soon after any signal fails.
//
// Times are milliseconds since boot (the caller's millis()), so setting the clock changes nothing.
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_standby.cpp).
// Design: docs/pces/standby_protocol_spec.md.

#include <stdint.h>
#include <stddef.h>

#define STANDBY_KEY_BYTES        4        // the primary is set by its 4-byte key prefix
#define STANDBY_FULL_KEY_BYTES   32       // and its full public key, once pinned
// A clock earlier than this (2025-01-01) is taken as not set: MeshCore starts at a 2024 date.
#define STANDBY_CLOCK_SET_MIN    1735689600UL
// With the advert check off, the first advert after a start may be this old by our clock.
#define STANDBY_ADVERT_FRESH_H_DEF 24
#define STANDBY_HASH_BYTES       8        // packet hashes (MeshCore's MAX_HASH_SIZE)
#define STANDBY_PENDING          32       // floods remembered, waiting for or past the primary's copy
#define STANDBY_RING_MAX         200      // outcomes kept: the significance test looks back up to this many
#define STANDBY_N_MAX            100      // the most floods_n accepts
// The relay ratio fails only when a primary still relaying at ratio x its baseline would relay that few
// less often than this. It is tested after every flood (about 50,000 a week at a busy station), so it must
// be small. Chosen by replay on a week of real flood timing (docs/pces/standby_protocol_spec.md, Validation).
#ifndef STANDBY_FAIL_P
  #define STANDBY_FAIL_P         1e-4
#endif
#define STANDBY_BASE_CLAMP       0.02     // the rate tested against is taken within [this, 1 - this]
#define STANDBY_DONE_KEEP_WINDOWS 4       // a settled flood is remembered this many windows, so later copies aren't counted again
#define STANDBY_BASE_HALF_LIFE_S 172800UL // the baseline halves its weight every 48 h
#define STANDBY_MARGIN_HOLD_S    900UL    // the margin must stay low this long to count as failing
#define STANDBY_MIN_LINK_W       3.0f     // link stats weight needed before the margin is judged
#define STANDBY_TAKEOVER_JITTER_S 60      // a takeover waits 0 to this many seconds

// Defaults and limits of the settings.
#define STANDBY_WINDOW_S_DEF     4
#define STANDBY_WINDOW_S_MAX     15
#define STANDBY_RATIO_PCT_DEF    50
#define STANDBY_RATIO_PCT_MIN    10
#define STANDBY_RATIO_PCT_MAX    90
#define STANDBY_N_DEF            20
#define STANDBY_N_MIN            10
#define STANDBY_MARGIN_DB_DEF    0
#define STANDBY_MARGIN_DB_LIMIT  30       // -30 to +30 dB
#define STANDBY_RECOVER_MIN_DEF  120
#define STANDBY_RECOVER_MIN_MIN  10
#define STANDBY_RECOVER_MIN_MAX  1440

// What a standby holds back while in standby.
enum StandbyFloods : uint8_t {
  STANDBY_FLOODS_ALL = 0,
  STANDBY_FLOODS_UNSCOPED = 1,
};

// What onAdvert made of an advert.
enum StandbyAdvert : uint8_t {
  STANDBY_ADVERT_IGNORED = 0,   // not the primary's, relayed, or not newer
  STANDBY_ADVERT_COUNTED = 1,
  STANDBY_ADVERT_PINNED = 2,    // counted, and the full key pinned from it now (to be saved)
};

// Why the standby is in its state (the last change).
enum StandbyReason : uint8_t {
  STANDBY_WHY_START = 0,     // just started or set: active until the primary is proven healthy
  STANDBY_WHY_HEALTHY = 1,   // the primary proven healthy: standing by
  STANDBY_WHY_RATIO = 2,     // the primary stopped relaying floods it used to
  STANDBY_WHY_MARGIN = 3,    // the link to the primary fell below the margin
  STANDBY_WHY_ADVERT = 4,    // no advert from the primary for too long
};

struct StandbyFlood {
  uint8_t  hash[STANDBY_HASH_BYTES];
  uint32_t t_ms;     // when its first copy was heard
  uint8_t  state;    // 0: empty, 1: waiting for the primary's copy, 2: settled
};

class StandbyWatch {
  // Settings
  uint8_t _primary[STANDBY_KEY_BYTES];
  uint8_t _primary_key[STANDBY_FULL_KEY_BYTES];   // all zero until pinned
  bool _set;
  bool _pinned;
  uint8_t _floods;
  uint8_t _window_s, _ratio_pct, _n;
  int8_t _margin_db;
  uint8_t _advert_h;            // 0: advert silence not checked
  uint16_t _recover_min;

  // State
  bool _active;
  uint8_t _why;
  uint32_t _since_ms;
  uint32_t _pending_takeover_ms;   // 0: none; else the uptime at which to take over if still failing
  uint8_t _pending_why;
  uint32_t _healthy_since_ms;      // 0: not healthy now
  uint32_t _floods_since_healthy;

  StandbyFlood _recent[STANDBY_PENDING];
  uint8_t _ring[(STANDBY_RING_MAX + 7) / 8];   // 1 bit per outcome: relayed
  uint8_t _ring_pos, _ring_len;

  float _base_relayed, _base_heard;   // aged weights
  uint32_t _base_t_ms;

  bool _has_margin;
  float _margin;
  uint32_t _margin_low_since_ms;   // 0: margin not low

  bool _advert_heard;
  uint32_t _advert_ms;
  uint32_t _advert_ts;             // the sender's timestamp of the last one counted

  uint32_t _rng;

  // Counters since boot or clearCounters()
  uint32_t _relayed, _missed, _held;
  uint16_t _changes;

  void resetState(uint32_t now_ms);
  void addOutcome(bool relayed, uint32_t now_ms);
  void ageBaseline(uint32_t now_ms);
  void expire(uint32_t now_ms);
  StandbyFlood* find(const uint8_t* hash);
  StandbyFlood* slotFor(uint32_t now_ms);
  uint8_t failing(uint32_t now_ms) const;   // a STANDBY_WHY_* failure reason, or 0
  int relayedInLast(int count) const;
  bool ratioFailing() const;
  void change(bool active, uint8_t why, uint32_t now_ms);
  uint32_t nextRandom();

public:
  StandbyWatch();

  // The primary by its 4-byte key prefix, or NULL for off. Setting it (again) starts over, active,
  // with no key pinned.
  void setPrimary(const uint8_t* key4, uint32_t now_ms);
  // Pins the primary's full public key (when it starts with the prefix set). False if it doesn't.
  bool pinPrimary(const uint8_t* full_key);
  bool isSet() const { return _set; }
  bool isPinned() const { return _pinned; }
  const uint8_t* primary() const { return _primary; }
  const uint8_t* primaryKey() const { return _primary_key; }   // all zero until pinned
  // Whether a public key is the primary's: the full key once pinned, else the prefix.
  bool isPrimaryKey(const uint8_t* pub_key) const;

  void setFloods(uint8_t floods) { _floods = (floods == STANDBY_FLOODS_UNSCOPED) ? (uint8_t)STANDBY_FLOODS_UNSCOPED : (uint8_t)STANDBY_FLOODS_ALL; }
  uint8_t floods() const { return _floods; }
  bool setWindow(int s);
  uint8_t windowS() const { return _window_s; }
  bool setRatio(int pct);
  uint8_t ratioPct() const { return _ratio_pct; }
  bool setN(int n);
  uint8_t n() const { return _n; }
  bool setMargin(int db);
  int8_t marginDb() const { return _margin_db; }
  void setAdvertHours(uint8_t h) { _advert_h = h; }
  uint8_t advertHours() const { return _advert_h; }
  bool setRecover(int minutes);
  uint16_t recoverMin() const { return _recover_min; }
  void seed(uint32_t s) { _rng = s ? s : 1; }

  // Whether a path hash (the first len bytes of a key) is the primary's.
  bool isPrimaryHash(const uint8_t* hash, uint8_t len) const;

  // A flood copy heard (every copy, duplicates included). *hash*: its packet hash (8 bytes);
  // *path*: hop_count hashes of hash_size bytes, the last one the repeater that sent this copy.
  void onFlood(const uint8_t* hash, const uint8_t* path, uint8_t hop_count, uint8_t hash_size, uint32_t now_ms);

  // An advert with a good signature. Counted when it is the primary's (isPrimaryKey), heard directly
  // (*direct*: no hops in its path; a relayed copy may come from anywhere, a bridge included) and newer
  // than the last one counted (a replayed old advert isn't). The first one after a start has nothing to
  // be newer than: it counts only if no older by *clock_now* (our clock, seconds) than the advert
  // check's hours (STANDBY_ADVERT_FRESH_H_DEF when off), unless our clock isn't set.
  // With no key pinned, the first one counted pins the sender's full key (STANDBY_ADVERT_PINNED).
  uint8_t onAdvert(const uint8_t* pub_key, bool direct, uint32_t timestamp, uint32_t clock_now, uint32_t now_ms);

  // The primary's link margin in dB, or has = false when not known (link stats off or too few samples).
  void setMargin(bool has, float margin_db, uint32_t now_ms);

  // Call often (every loop is fine): settles floods whose window passed, and changes state.
  void tick(uint32_t now_ms);

  // True when a flood of this kind is to be held back now. Counts the ones held.
  bool holds(bool unscoped);

  bool active() const { return !_set || _active; }
  uint8_t reason() const { return _why; }
  uint32_t sinceMs() const { return _since_ms; }
  bool takeoverPending() const { return _pending_takeover_ms != 0; }
  // The current relay ratio over the outcomes kept, and the baseline; -1 when not known.
  float ratioNow() const;
  float ratioBase() const;
  bool hasMargin() const { return _has_margin; }
  float margin() const { return _margin; }
  // Seconds since the primary's last counted advert, or -1 when none was heard.
  long advertAgeS(uint32_t now_ms) const;

  uint32_t relayed() const { return _relayed; }
  uint32_t missed() const { return _missed; }
  uint32_t held() const { return _held; }
  uint16_t changes() const { return _changes; }
  void clearCounters();

  static const char* reasonName(uint8_t why);
  // The decode limit of a LoRa spreading factor, dB SNR (Semtech: -7.5 at SF7, 2.5 dB lower per step).
  static float decodeLimit(uint8_t sf);
  // The chance of at most k successes in m trials of probability p (the binomial lower tail).
  static double binomialTail(int k, int m, double p);
};
