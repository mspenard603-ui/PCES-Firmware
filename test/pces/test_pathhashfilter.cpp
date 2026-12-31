// Host test for src/helpers/PathHashFilter (pces.minhash).
//   g++ -std=c++17 -I src/helpers -o /tmp/tf test/pces/test_pathhashfilter.cpp src/helpers/PathHashFilter.cpp && /tmp/tf
#include "PathHashFilter.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  PathHashFilter f;
  char out[100];

  // Off by default: every size relayed, nothing counted.
  CHECK(f.minSize() == 1);
  CHECK(!f.isOn());
  CHECK(!f.blocks(1));
  CHECK(!f.blocks(2));
  CHECK(!f.blocks(3));
  CHECK(f.dropped() == 0);
  f.format(out, sizeof(out));
  CHECK(strcmp(out, "> 1 (off: every flood relayed)") == 0);

  // 2: 1-byte floods held back and counted, wider ones relayed.
  CHECK(f.setMin(2));
  CHECK(f.isOn());
  CHECK(f.blocks(1));
  CHECK(f.blocks(1));
  CHECK(!f.blocks(2));
  CHECK(!f.blocks(3));
  CHECK(f.dropped() == 2);
  f.format(out, sizeof(out));
  CHECK(strcmp(out, "> 2 (1-byte floods not relayed) dropped=2") == 0);

  // 3: only 3-byte floods relayed.
  CHECK(f.setMin(3));
  CHECK(f.blocks(2));
  CHECK(!f.blocks(3));
  CHECK(f.dropped() == 3);
  f.format(out, sizeof(out));
  CHECK(strcmp(out, "> 3 (1- and 2-byte floods not relayed) dropped=3") == 0);

  // Out of range: refused, the setting kept.
  CHECK(!f.setMin(0));
  CHECK(!f.setMin(4));
  CHECK(f.minSize() == 3);

  f.clearCounters();
  CHECK(f.dropped() == 0);
  CHECK(f.setMin(1));
  CHECK(!f.blocks(1));

  if (fails == 0) {
    printf("all path hash filter tests passed\n");
  }
  return fails == 0 ? 0 : 1;
}
