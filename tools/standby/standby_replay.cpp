// Replays recorded flood copies through the firmware's StandbyWatch (src/helpers/StandbyWatch.cpp),
// as a standby at the recording station watching one primary would have seen them.
//
// Build and run (from the repository root):
//   g++ -std=c++17 -O2 -I src/helpers -o /tmp/standby_replay tools/standby/standby_replay.cpp src/helpers/StandbyWatch.cpp
//   python3 tools/standby/export_copies.py packets.db > copies.csv
//   /tmp/standby_replay F7C3A1B2 < copies.csv
// Options after the key: window=4 ratio=50 n=20 recover=120 floods=all|unscoped (as the CLI settings).
//
// Input, one flood copy per line, oldest first:  t_ms,packet_hash_hex,scoped(0|1),hop_width,path_hex
// (path_hex: the hops concatenated, source side first; empty for a zero-hop copy).
// Leaves out the link-margin and advert signals: the recording has no link stats, and its adverts
// aren't replayed here. Reports each change of state and a summary.

#include "StandbyWatch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Hex into bytes; returns the number of bytes, or -1.
static int parseHex(const char* hex, size_t hex_len, uint8_t* out, int out_max) {
  if (hex_len % 2 != 0) return -1;
  int n = (int)(hex_len / 2);
  if (n > out_max) return -1;
  for (int i = 0; i < n; i++) {
    int hi = hexValue(hex[2 * i]);
    int lo = hexValue(hex[2 * i + 1]);
    if (hi < 0 || lo < 0) return -1;
    out[i] = (uint8_t)((hi << 4) | lo);
  }
  return n;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "usage: standby_replay <primary key, 8 hex digits> [window=S ratio=PCT n=N recover=MIN floods=all|unscoped] < copies.csv\n");
    return 2;
  }
  uint8_t key[STANDBY_KEY_BYTES];
  if (strlen(argv[1]) < 8 || parseHex(argv[1], 8, key, STANDBY_KEY_BYTES) != STANDBY_KEY_BYTES) {
    fprintf(stderr, "the primary's key: 8 hex digits or more\n");
    return 2;
  }

  StandbyWatch w;
  w.seed(12345);
  bool settings_ok = true;
  for (int i = 2; i < argc; i++) {
    const char* eq = strchr(argv[i], '=');
    if (eq == NULL) {
      settings_ok = false;
      break;
    }
    int value = atoi(eq + 1);
    if (strncmp(argv[i], "window=", 7) == 0) {
      settings_ok = settings_ok && w.setWindow(value);
    } else if (strncmp(argv[i], "ratio=", 6) == 0) {
      settings_ok = settings_ok && w.setRatio(value);
    } else if (strncmp(argv[i], "n=", 2) == 0) {
      settings_ok = settings_ok && w.setN(value);
    } else if (strncmp(argv[i], "recover=", 8) == 0) {
      settings_ok = settings_ok && w.setRecover(value);
    } else if (strcmp(argv[i], "floods=unscoped") == 0) {
      w.setFloods(STANDBY_FLOODS_UNSCOPED);
    } else if (strcmp(argv[i], "floods=all") == 0) {
      w.setFloods(STANDBY_FLOODS_ALL);
    } else {
      settings_ok = false;
    }
  }
  if (!settings_ok) {
    fprintf(stderr, "a setting is unknown or out of range\n");
    return 2;
  }

  char line[1024];
  bool started = false;
  unsigned long long first_ms = 0, last_ms = 0, standby_ms = 0;
  unsigned long long state_since = 0;
  uint32_t clock_ms = 0;              // the watch's own clock: ms since the first copy (+1)
  bool was_active = true;
  unsigned long copies = 0, floods_heard = 0, floods_held = 0, bad_lines = 0;
  // Packet hashes already counted as a flood (to count floods held, once each).
  static uint8_t seen[4096][STANDBY_HASH_BYTES];
  static unsigned long long seen_t[4096];

  while (fgets(line, sizeof(line), stdin)) {
    char* fields[5];
    int nf = 0;
    char* p = line;
    fields[nf++] = p;
    while (*p && nf < 5) {
      if (*p == ',') {
        *p = 0;
        fields[nf++] = p + 1;
      }
      p++;
    }
    if (nf < 5) {
      bad_lines++;
      continue;
    }
    char* nl = strpbrk(fields[4], "\r\n");
    if (nl) *nl = 0;

    unsigned long long t_ms = strtoull(fields[0], NULL, 10);
    uint8_t hash[STANDBY_HASH_BYTES];
    memset(hash, 0, sizeof(hash));
    size_t hash_hex_len = strlen(fields[1]);
    if (hash_hex_len > 2 * STANDBY_HASH_BYTES) hash_hex_len = 2 * STANDBY_HASH_BYTES;
    if (parseHex(fields[1], hash_hex_len, hash, STANDBY_HASH_BYTES) < 1) {
      bad_lines++;
      continue;
    }
    bool scoped = fields[2][0] == '1';
    int width = atoi(fields[3]);
    uint8_t path[64];
    int path_bytes = parseHex(fields[4], strlen(fields[4]), path, sizeof(path));
    if (path_bytes < 0 || width < 1 || width > 3 || path_bytes % width != 0) {
      bad_lines++;
      continue;
    }

    if (!started) {
      started = true;
      first_ms = t_ms;
      last_ms = t_ms;
      state_since = t_ms;
      w.setPrimary(key, 1);
    }
    if (t_ms < last_ms) t_ms = last_ms;   // out of order by a little: taken as simultaneous

    // Tick through the gap, a second at a time, as the firmware's loop would.
    while (last_ms + 1000ULL <= t_ms) {
      last_ms += 1000ULL;
      clock_ms = (uint32_t)(last_ms - first_ms + 1);
      w.tick(clock_ms);
      if (w.active() != was_active) {
        if (!was_active) standby_ms += last_ms - state_since;
        printf("%+9.2fh  %s (%s)  ratio=%.2f base=%.2f\n", (last_ms - first_ms) / 3600000.0,
               w.active() ? "ACTIVE " : "STANDBY", StandbyWatch::reasonName(w.reason()), w.ratioNow(), w.ratioBase());
        was_active = w.active();
        state_since = last_ms;
      }
    }
    last_ms = t_ms;
    clock_ms = (uint32_t)(t_ms - first_ms + 1);

    copies++;
    // A flood seen for the first time: would the standby have held it back (relayed it, active)?
    unsigned slot = (hash[0] | (hash[1] << 8)) % 4096;
    bool first_copy = memcmp(seen[slot], hash, STANDBY_HASH_BYTES) != 0 || t_ms - seen_t[slot] > 60000ULL;
    if (first_copy) {
      memcpy(seen[slot], hash, STANDBY_HASH_BYTES);
      seen_t[slot] = t_ms;
      floods_heard++;
      if (w.holds(!scoped)) floods_held++;
    }
    w.onFlood(hash, path, (uint8_t)(path_bytes / width), (uint8_t)width, clock_ms);
  }
  if (!started) {
    fprintf(stderr, "no copies read (%lu bad lines)\n", bad_lines);
    return 1;
  }
  if (!was_active) standby_ms += last_ms - state_since;
  double hours = (last_ms - first_ms) / 3600000.0;
  printf("\n%.1f h, %lu copies, %lu floods (%lu bad lines)\n", hours, copies, floods_heard, bad_lines);
  printf("primary relayed %lu, missed %lu of the floods it was watched for; baseline %.2f\n",
         (unsigned long)w.relayed(), (unsigned long)w.missed(), w.ratioBase());
  printf("in standby %.1f %% of the time; changes %u; floods held back %lu (%.1f %%)\n",
         hours > 0 ? 100.0 * standby_ms / (last_ms - first_ms) : 0.0, (unsigned)w.changes(), floods_held,
         floods_heard ? 100.0 * floods_held / floods_heard : 0.0);
  printf("now %s (%s)\n", w.active() ? "active" : "standby", StandbyWatch::reasonName(w.reason()));
  return 0;
}
