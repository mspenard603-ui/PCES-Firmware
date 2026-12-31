// Host test for src/helpers/PathHashStats (get pces.hashsize).
//   g++ -std=c++17 -I src/helpers -o /tmp/tp test/pces/test_pathhash.cpp src/helpers/PathHashStats.cpp && /tmp/tp
#include "PathHashStats.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main() {
  PathHashStats s;
  char out[200];

  s.format(out, sizeof(out), 0);
  CHECK(strcmp(out, "> no floods heard yet; 0h") == 0);
  CHECK(s.newSharePct(1) == -1);

  // Three new 1-byte floods (one an advert) and one copy; one new 2-byte flood with two copies.
  s.record(1, true, false, 200);
  s.record(1, true, true, 300);
  s.record(1, true, false, 200);
  s.record(1, false, false, 200);
  s.record(2, true, false, 250);
  s.record(2, false, false, 250);
  s.record(2, false, true, 250);    // a copy of an advert: not a new advert
  s.record(0, true, false, 999);    // not a hash size: ignored
  s.record(4, true, false, 999);

  CHECK(s.newFloods(1) == 3);
  CHECK(s.copies(1) == 1);
  CHECK(s.adverts(1) == 1);
  CHECK(s.newFloods(2) == 1);
  CHECK(s.copies(2) == 2);
  CHECK(s.adverts(2) == 0);
  CHECK(s.newFloods(3) == 0);
  CHECK(s.airtimeMs(1) == 900);
  CHECK(s.airtimeMs(2) == 750);
  CHECK(s.newSharePct(1) == 75);                   // 3 of 4 new floods
  CHECK(s.airtimeSharePct(1) == 55);               // 900 of 1650 ms
  CHECK(s.newFloods(0) == 0 && s.newFloods(4) == 0);

  s.format(out, sizeof(out), 3 * 3600000UL + 5);
  CHECK(strcmp(out, "> new 1B=3 2B=1 3B=0 (1B 75%); copies 1B=1 2B=2 3B=0; adverts 1B=1 2B=0 3B=0; air 1B 55%; 3h") == 0);
  printf("%s (%d chars)\n", out, (int)strlen(out));

  // A long count still fits a remote reply (MAX the CLI sends, ~160).
  PathHashStats big;
  for (uint32_t i = 0; i < 200000; i++) {
    big.record((uint8_t)(1 + i % 3), i % 5 != 0, i % 50 == 0, 300);
  }
  big.format(out, sizeof(out), 1000 * 3600000UL);
  CHECK(strlen(out) < 160);
  printf("%s (%d chars)\n", out, (int)strlen(out));

  s.clear(10 * 3600000UL);
  CHECK(s.newFloods(1) == 0 && s.copies(2) == 0 && s.airtimeMs(1) == 0);
  s.format(out, sizeof(out), 12 * 3600000UL);
  CHECK(strcmp(out, "> no floods heard yet; 2h") == 0);

  if (fails == 0) {
    printf("all path hash stats tests passed\n");
  }
  return fails == 0 ? 0 : 1;
}
