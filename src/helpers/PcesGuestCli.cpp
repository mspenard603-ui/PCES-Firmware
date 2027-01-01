#include "PcesGuestCli.h"

#include "CommandRenames.h"

#include <string.h>

static const int CLI_HEADER_BYTES = 5;      // timestamp (4) and flags (1)
static const int COMMAND_MAX = 160;         // the longest command text looked at
static const int PREFIX_BYTES = 3;          // the companion's "xx|" prefix

// Read-only, so a guest learns how the repeater shares airtime, what the standby and the bridge guard
// are doing, and which path hash sizes it relays, but changes nothing.
static const char* const GUEST_COMMANDS[] = {
  "get pces.reserve",
  "get pces.reserve.fair",
  "get pces.reserve.throttle",
  "get pces.reserve.stats",
  "get pces.reserve.load",
  "get pces.reserve.top",
  "get pces.reserve.hour",
  "get pces.standby",
  "get pces.standby.key",
  "get pces.standby.cfg",
  "get pces.bridge",
  "get minhash",
  "get phycrcfix.tail",
  "get phycrcfix.chan",
  "get phycrcfix.chan.tags",
};

bool pcesGuestMayRun(const uint8_t* data, int len) {
  if (data == NULL || len <= CLI_HEADER_BYTES) {
    return false;
  }
  int text_len = len - CLI_HEADER_BYTES;
  if (text_len > COMMAND_MAX) {
    text_len = COMMAND_MAX;
  }
  char command[COMMAND_MAX + 1];
  memcpy(command, &data[CLI_HEADER_BYTES], text_len);
  command[text_len] = 0;

  const char* text = command;
  while (*text == ' ') {
    text++;
  }
  // The same test as the command handler's for the optional prefix.
  if (strlen(text) > 4 && text[2] == '|') {
    text += PREFIX_BYTES;
  }

  // Old names of renamed commands are let through as their new ones (the handler renames them too).
  char renamed[COMMAND_MAX + 24];
  text = renamedCommand(text, renamed, sizeof(renamed));

  int count = sizeof(GUEST_COMMANDS) / sizeof(GUEST_COMMANDS[0]);
  for (int i = 0; i < count; i++) {
    if (strcmp(text, GUEST_COMMANDS[i]) == 0) {
      return true;
    }
  }
  return false;
}
