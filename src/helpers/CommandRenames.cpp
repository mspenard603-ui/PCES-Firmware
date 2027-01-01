#include "CommandRenames.h"

#include <string.h>

struct CommandRename {
  const char* old_name;
  const char* new_name;
};

static const CommandRename RENAMES[] = {
  { "pces.minhash", "minhash" },
  { "pces.tail", "phycrcfix.tail" },
  { "pces.chan", "phycrcfix.chan" },
};

static const char* const VERBS[] = { "get ", "set ", "" };

const char* renamedCommand(const char* command, char* buf, size_t buf_size) {
  int verb_count = sizeof(VERBS) / sizeof(VERBS[0]);
  int rename_count = sizeof(RENAMES) / sizeof(RENAMES[0]);
  for (int v = 0; v < verb_count; v++) {
    size_t verb_len = strlen(VERBS[v]);
    if (strncmp(command, VERBS[v], verb_len) != 0) {
      continue;
    }
    const char* name = &command[verb_len];
    for (int r = 0; r < rename_count; r++) {
      size_t old_len = strlen(RENAMES[r].old_name);
      if (strncmp(name, RENAMES[r].old_name, old_len) != 0) {
        continue;
      }
      char after = name[old_len];
      if (after != 0 && after != ' ' && after != '.') {
        continue;
      }
      const char* rest = &name[old_len];
      size_t needed = verb_len + strlen(RENAMES[r].new_name) + strlen(rest) + 1;
      if (needed > buf_size) {
        return command;   // too long to rewrite: left as it is (and unknown)
      }
      strcpy(buf, VERBS[v]);
      strcat(buf, RENAMES[r].new_name);
      strcat(buf, rest);
      return buf;
    }
  }
  return command;
}
