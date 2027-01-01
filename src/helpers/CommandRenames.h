#pragma once

// Commands that were renamed after a release. A repeater still accepts the old name, so a person or a
// console that learned it keeps working after an update; only the new name is documented.
//
//   pces.minhash  -> minhash         (v1.1.9; not part of PCES's own operation)
//   pces.tail     -> phycrcfix.tail  (v1.1.9; the packet guard works around the LoRa CRC's blind spot)
//   pces.chan     -> phycrcfix.chan  (v1.1.9; and pces.chan.tags, pces.chan.clear)

#include <stddef.h>

// The command with an old name replaced by its new one, written into *buf*; otherwise *command*
// itself. The name may follow "get " or "set ", and must end the command or be followed by a space
// or a '.' ("pces.chan.tags" is renamed, "pces.channel" is not).
const char* renamedCommand(const char* command, char* buf, size_t buf_size);
