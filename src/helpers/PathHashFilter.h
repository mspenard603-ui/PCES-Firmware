#pragma once

#include <stdint.h>
#include <stddef.h>

// pces.minhash: floods whose path hash size (1, 2 or 3 bytes per hop, chosen by the sender's companion
// with path.hash.mode; relays keep it) is below the minimum are not relayed. 1, the default, relays
// every flood. Direct packets name their relays and are never filtered by it.
//
// Why: on a mesh that has moved to 2-byte paths, 1-byte hashes no longer tell repeaters apart, and loop
// detection can't work on them. The cost: every sender still on 1-byte paths (the companion default)
// loses this repeater: their channel messages, DMs, ACKs and adverts.

static const uint8_t PATH_HASH_MIN_OFF = 1;     // every hash size relayed
static const uint8_t PATH_HASH_MIN_MAX = 3;     // the widest hash size a packet can carry

class PathHashFilter {
public:
  PathHashFilter();

  // The smallest path hash size relayed, 1 to 3. Anything else is refused (false).
  bool setMin(uint8_t min_size);
  uint8_t minSize() const;
  bool isOn() const;

  // Whether a flood with this path hash size is held back (counted when it is).
  bool blocks(uint8_t hash_size);

  uint32_t dropped() const;
  void clearCounters();

  // "> 2 (1-byte floods not relayed) dropped=812", or "> 1 (off: every flood relayed)".
  void format(char* out, size_t out_size) const;

private:
  uint8_t _min_size;
  uint32_t _dropped;
};
