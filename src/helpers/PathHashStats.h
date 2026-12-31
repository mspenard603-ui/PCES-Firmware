#pragma once

#include <stdint.h>
#include <stddef.h>

// Floods heard, counted by the path hash size their sender chose (1, 2 or 3 bytes per hop: the
// companion's path.hash.mode; relays keep it). For `get pces.hashsize`: how much of the traffic a
// repeater hears would be lost if 1-byte floods were not relayed. Counting only: nothing is dropped.
//
// Every received copy is counted once: as new (the first copy of that flood) or as a copy (one already
// heard), with its airtime. Adverts are also counted apart (new ones only), as each is one node's
// own setting. Since the restart or `clear stats`.

static const int PATH_HASH_SIZES = 3;

class PathHashStats {
public:
  PathHashStats();

  // One received flood copy: its path hash size (1-3), whether it is the first copy heard, whether it
  // is an advert, and its airtime. Other sizes are ignored.
  void record(uint8_t hash_size, bool is_new, bool is_advert, uint32_t airtime_ms);
  void clear(uint32_t now_ms);

  uint32_t newFloods(uint8_t hash_size) const;
  uint32_t copies(uint8_t hash_size) const;
  uint32_t adverts(uint8_t hash_size) const;
  uint32_t airtimeMs(uint8_t hash_size) const;

  // Percent of new floods, and of the airtime of every copy, that were 1-byte; -1 when none were heard.
  int newSharePct(uint8_t hash_size) const;
  int airtimeSharePct(uint8_t hash_size) const;

  // "> new 1B=812 2B=430 3B=10 (1B 64%); copies 1B=3401 2B=1800 3B=20; adverts 1B=40 2B=25 3B=0;
  //  air 1B 63%; 27h". Fits a remote CLI reply.
  void format(char* out, size_t out_size, uint32_t now_ms) const;

private:
  struct Counts {
    uint32_t new_floods;
    uint32_t copies;
    uint32_t adverts;
    uint32_t airtime_ms;
  };
  Counts _by_size[PATH_HASH_SIZES];
  uint32_t _since_ms;

  const Counts* countsFor(uint8_t hash_size) const;
};
