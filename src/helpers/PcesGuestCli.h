#pragma once

// PCES read-only commands for guests. A client logged in without admin rights may send the CLI
// commands listed here (the airtime reserve's settings and counters, the persistent sources, the
// standby state, the bridge guard's switch and counts) and gets the same reply an admin would. Every other command from a guest is
// ignored, as stock firmware ignores all of them.
//
// Plain C++ without Arduino, so it can be tested on a host (test/pces/test_guestcli.cpp).

#include <stdint.h>

// True when the CLI text message *data* (len bytes: a 4-byte timestamp, a flags byte, then the
// command, perhaps padded with zeros) holds a command a guest may run. Leading spaces and the
// companion's optional "xx|" prefix are skipped, as the command handler skips them.
bool pcesGuestMayRun(const uint8_t* data, int len);
