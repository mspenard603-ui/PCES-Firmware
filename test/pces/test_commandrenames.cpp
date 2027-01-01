// Host test for src/helpers/CommandRenames (old names of renamed commands still answer).
//   g++ -std=c++17 -I src/helpers -o /tmp/tr test/pces/test_commandrenames.cpp src/helpers/CommandRenames.cpp && /tmp/tr
#include "CommandRenames.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// The command as the handler will see it.
static bool becomes(const char* command, const char* expected) {
  char buf[64];
  const char* out = renamedCommand(command, buf, sizeof(buf));
  if (strcmp(out, expected) != 0) {
    printf("  %s -> %s (expected %s)\n", command, out, expected);
    return false;
  }
  return true;
}

int main() {
  // Old names, with every verb and suffix they had.
  CHECK(becomes("get pces.minhash", "get minhash"));
  CHECK(becomes("set pces.minhash 2", "set minhash 2"));
  CHECK(becomes("get pces.tail", "get phycrcfix.tail"));
  CHECK(becomes("set pces.tail count", "set phycrcfix.tail count"));
  CHECK(becomes("pces.tail.clear", "phycrcfix.tail.clear"));
  CHECK(becomes("get pces.chan", "get phycrcfix.chan"));
  CHECK(becomes("set pces.chan on", "set phycrcfix.chan on"));
  CHECK(becomes("get pces.chan.tags", "get phycrcfix.chan.tags"));
  CHECK(becomes("set pces.chan.tags nhmesh,test", "set phycrcfix.chan.tags nhmesh,test"));
  CHECK(becomes("pces.chan.clear", "phycrcfix.chan.clear"));

  // New names and everything else are left alone.
  CHECK(becomes("get minhash", "get minhash"));
  CHECK(becomes("set phycrcfix.tail on", "set phycrcfix.tail on"));
  CHECK(becomes("get pces.reserve", "get pces.reserve"));
  CHECK(becomes("get pces.bridge", "get pces.bridge"));
  CHECK(becomes("reboot", "reboot"));
  CHECK(becomes("", ""));

  // Near misses: the old name must end the command or be followed by a space or a '.'.
  CHECK(becomes("get pces.channel", "get pces.channel"));
  CHECK(becomes("get pces.tails", "get pces.tails"));
  CHECK(becomes("get pces.minhashx", "get pces.minhashx"));
  CHECK(becomes("xget pces.tail", "xget pces.tail"));

  // Too long to rewrite in the buffer given: left as it is.
  char small[12];
  const char* command = "set pces.tail count";
  CHECK(renamedCommand(command, small, sizeof(small)) == command);

  if (fails == 0) {
    printf("OK\n");
  }
  return fails == 0 ? 0 : 1;
}
