// Host test for src/helpers/PcesGuestCli (guests may run the PCES read-only commands).
//   g++ -std=c++17 -I src/helpers -o /tmp/tg test/pces/test_guestcli.cpp src/helpers/PcesGuestCli.cpp && /tmp/tg
#include "PcesGuestCli.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const int HEADER = 5;

// A CLI text message as it arrives: timestamp, flags, the command, then *padding* zero bytes.
static bool guestMay(const char* command, int padding = 0) {
  uint8_t data[200];
  memset(data, 0, sizeof(data));
  int n = strlen(command);
  memcpy(&data[HEADER], command, n);
  return pcesGuestMayRun(data, HEADER + n + padding);
}

int main() {
  // Every read-only command on the list.
  CHECK(guestMay("get pces.reserve"));
  CHECK(guestMay("get pces.reserve.fair"));
  CHECK(guestMay("get pces.reserve.throttle"));
  CHECK(guestMay("get pces.reserve.stats"));
  CHECK(guestMay("get pces.reserve.load"));
  CHECK(guestMay("get pces.reserve.top"));
  CHECK(guestMay("get pces.reserve.hour"));
  CHECK(guestMay("get pces.standby"));
  CHECK(guestMay("get pces.standby.key"));
  CHECK(guestMay("get pces.standby.cfg"));
  CHECK(guestMay("get pces.bridge"));
  CHECK(guestMay("get minhash"));
  CHECK(!guestMay("set minhash 2"));
  CHECK(guestMay("get phycrcfix.tail"));
  CHECK(guestMay("get phycrcfix.chan"));
  CHECK(guestMay("get phycrcfix.chan.tags"));
  CHECK(guestMay("get prune"));
  CHECK(guestMay("get prune.from"));
  CHECK(guestMay("get prune.expire"));
  CHECK(guestMay("get prune.server"));

  // Padding (encryption blocks), leading spaces and the companion prefix are allowed.
  CHECK(guestMay("get pces.reserve.hour", 11));
  CHECK(guestMay("  get pces.standby"));
  CHECK(guestMay("a1|get pces.reserve"));

  // Settings, other commands, near misses and trailing text are not.
  CHECK(!guestMay("set pces.reserve 50"));
  CHECK(!guestMay("set pces.standby off"));
  CHECK(!guestMay("pces.bridge.clear"));
  CHECK(!guestMay("pces.bridge.list"));
  CHECK(!guestMay("set pces.bridge on"));
  CHECK(!guestMay("set phycrcfix.tail on"));
  CHECK(!guestMay("set phycrcfix.chan.tags test"));
  CHECK(!guestMay("phycrcfix.tail.clear"));
  CHECK(!guestMay("set prune on"));
  CHECK(!guestMay("set prune.from 8806"));
  CHECK(!guestMay("prune.clear"));
  CHECK(!guestMay("prune.server.clear"));
  CHECK(!guestMay("prune.server.ask"));
  CHECK(!guestMay("get pces.load"));
  CHECK(!guestMay("password secret"));
  CHECK(!guestMay("reboot"));
  CHECK(!guestMay("get pces.reserve "));
  CHECK(!guestMay("get pces.reserve.hourx"));
  CHECK(!guestMay("get pces.reserv"));
  CHECK(!guestMay("GET PCES.RESERVE"));
  CHECK(!guestMay(""));

  // Too short or missing.
  uint8_t header_only[HEADER] = {0};
  CHECK(!pcesGuestMayRun(header_only, HEADER));
  CHECK(!pcesGuestMayRun(NULL, 40));

  // An over-long message is cut, never read past the buffer.
  uint8_t big[400];
  memset(big, 'x', sizeof(big));
  CHECK(!pcesGuestMayRun(big, sizeof(big)));

  if (fails == 0) {
    printf("OK\n");
  }
  return fails == 0 ? 0 : 1;
}
