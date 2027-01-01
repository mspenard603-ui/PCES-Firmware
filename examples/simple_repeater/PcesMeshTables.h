#pragma once

// The repeater's seen-table: the stock one (SimpleMeshTables) plus the tail guard (phycrcfix.tail,
// helpers/PacketGuard.h). A flood the stock check hasn't seen, but whose payload matches a seen one in
// everything but its last two bytes, is a copy damaged on the air (MeshCore issue #4040); with the
// guard on it counts as seen, so it is neither relayed nor handled here.

#include <Mesh.h>
#include <SHA256.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/PacketGuard.h>

class PcesMeshTables : public SimpleMeshTables {
  TailGuard _tail;

  // The tail key of a packet: SHA-256 of type, length and the payload less its last 2 bytes.
  // False when the packet isn't keyed (see TailGuard::eligible).
  static bool tailKey(const mesh::Packet* packet, uint8_t key[TAIL_KEY_BYTES]) {
    if (!TailGuard::eligible(packet->getPayloadType(), packet->isRouteFlood(), packet->payload_len)) {
      return false;
    }
    uint8_t head[2];
    TailGuard::keyHead(packet->getPayloadType(), packet->payload_len, head);
    SHA256 sha;
    sha.update(head, sizeof(head));
    sha.update(packet->payload, TailGuard::keyedLength(packet->payload_len));
    sha.finalize(key, TAIL_KEY_BYTES);
    return true;
  }

public:
  TailGuard& tail() { return _tail; }

  bool wasSeen(const mesh::Packet* packet) override {
    if (SimpleMeshTables::wasSeen(packet)) {
      return true;
    }
    if (_tail.mode() == GUARD_OFF) {
      return false;
    }
    uint8_t key[TAIL_KEY_BYTES];
    if (!tailKey(packet, key) || !_tail.knows(key)) {
      return false;
    }
    // Counted against the hop it came from: the last one in its path (none: heard from the sender).
    const uint8_t* last_hop = NULL;
    uint8_t hop_bytes = 0;
    if (packet->getPathHashCount() > 0) {
      hop_bytes = packet->getPathHashSize();
      last_hop = &packet->path[(packet->getPathHashCount() - 1) * hop_bytes];
    }
    return _tail.onMatch(last_hop, hop_bytes);
  }

  void markSeen(const mesh::Packet* packet) override {
    SimpleMeshTables::markSeen(packet);
    if (_tail.mode() == GUARD_OFF) {
      return;
    }
    uint8_t key[TAIL_KEY_BYTES];
    if (tailKey(packet, key)) {
      _tail.remember(key);
    }
  }

  void clear(const mesh::Packet* packet) override {
    SimpleMeshTables::clear(packet);
    forgetTail(packet);
  }

  // A flood found damaged by another check (the channel check): its key is let go, so the intact
  // copy, when it comes, isn't taken for a damaged copy of it.
  void forgetTail(const mesh::Packet* packet) {
    uint8_t key[TAIL_KEY_BYTES];
    if (tailKey(packet, key)) {
      _tail.forget(key);
    }
  }
};
