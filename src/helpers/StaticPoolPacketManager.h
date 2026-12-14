#pragma once

#include <Dispatcher.h>

class PacketQueue {
  mesh::Packet** _table;
  uint8_t* _pri_table;
  uint32_t* _schedule_table;
  int _size, _num;

public:
  PacketQueue(int max_entries);
  mesh::Packet* get(uint32_t now);
  bool add(mesh::Packet* packet, uint8_t priority, uint32_t scheduled_for);
  int count() const { return _num; }
  int countBefore(uint32_t now) const;
  mesh::Packet* itemAt(int i) const {
    if (i < 0 || i >= _num) return NULL;
    return _table[i];
  }
  mesh::Packet* removeByIdx(int i);
};

class StaticPoolPacketManager : public mesh::PacketManager {
  PacketQueue unused, send_queue, rx_queue;
  // PCES channel load (docs/pces/load_protocol_spec.md): how often the pool ran dry. Plain counters, they only
  // count; nothing else changes.
  int _pool_size;
  uint32_t _n_no_buffer;    // a buffer was asked for and none was free (a received packet dropped,
                            // or one of this node's own packets not made)
  uint32_t _n_queue_full;   // a packet dropped because the send or receive queue was full
  int _low_free;            // the fewest free buffers since takeLowFree() was last called

public:
  StaticPoolPacketManager(int pool_size);

  int getPoolSize() const { return _pool_size; }
  uint32_t getNoBufferCount() const { return _n_no_buffer; }
  uint32_t getQueueFullCount() const { return _n_queue_full; }
  // The fewest free buffers since the last call, then starts again from the number free now.
  int takeLowFree();

  mesh::Packet* allocNew() override;
  void free(mesh::Packet* packet) override;
  void queueOutbound(mesh::Packet* packet, uint8_t priority, uint32_t scheduled_for) override;
  mesh::Packet* getNextOutbound(uint32_t now) override;
  int getOutboundCount(uint32_t now) const override;
  int getOutboundTotal() const override;
  int getFreeCount() const override;
  mesh::Packet* getOutboundByIdx(int i) override;
  mesh::Packet* removeOutboundByIdx(int i) override;
  void queueInbound(mesh::Packet* packet, uint32_t scheduled_for) override;
  mesh::Packet* getNextInbound(uint32_t now) override;
};