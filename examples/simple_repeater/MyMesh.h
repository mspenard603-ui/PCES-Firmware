#pragma once

#include <Arduino.h>
#include <Mesh.h>
#include <RTClib.h>
#include <target.h>

#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  #include <InternalFileSystem.h>
#elif defined(RP2040_PLATFORM)
  #include <LittleFS.h>
#elif defined(ESP32)
  #include <SPIFFS.h>
  using File = fs::File;
#endif

#ifdef WITH_RS232_BRIDGE
#include "helpers/bridges/RS232Bridge.h"
#define WITH_BRIDGE
#endif

#ifdef WITH_ESPNOW_BRIDGE
#include "helpers/bridges/ESPNowBridge.h"
#define WITH_BRIDGE
#endif

#include <helpers/AdvertDataHelpers.h>
#include <helpers/ArduinoHelpers.h>
#include <helpers/ClientACL.h>
#include <helpers/CommonCLI.h>
#include <helpers/IdentityStore.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/StatsFormatHelper.h>
#include <helpers/TxtDataHelpers.h>
#include <helpers/RegionMap.h>
#include <helpers/RoutingPolicy.h>
#include "RateLimiter.h"
#include <helpers/LinkStats.h>
#include <helpers/LoadStats.h>
#include <helpers/AirtimeReserve.h>
#include <helpers/SourceFairness.h>
#include <helpers/BridgeGuard.h>
#include <helpers/StandbyWatch.h>
#include <helpers/PathHashFilter.h>
#include <helpers/PcesGuestCli.h>
#include <helpers/PacketGuard.h>
#include <helpers/FloodPrune.h>
#include <helpers/PruneServer.h>
#include "PcesMeshTables.h"
#if defined(PCES_OTA)
  #include <helpers/ota/PcesOta.h>
  #include <helpers/ota/OtaApply.h>
  #include <helpers/ota/SignerAllowlist.h>
  #if defined(NRF52_PLATFORM)
    #include <helpers/ota/OtaStoreFlashNrf52.h>
  #else
    #include <helpers/ota/OtaStoreFlashEsp32.h>
  #endif
#endif

#ifdef WITH_BRIDGE
extern AbstractBridge* bridge;
#endif

struct RepeaterStats {
  uint16_t batt_milli_volts;
  uint16_t curr_tx_queue_len;
  int16_t  noise_floor;
  int16_t  last_rssi;
  uint32_t n_packets_recv;
  uint32_t n_packets_sent;
  uint32_t total_air_time_secs;
  uint32_t total_up_time_secs;
  uint32_t n_sent_flood, n_sent_direct;
  uint32_t n_recv_flood, n_recv_direct;
  uint16_t err_events;                // was 'n_full_events'
  int16_t  last_snr;   // x 4
  uint16_t n_direct_dups, n_flood_dups;
  uint32_t total_rx_air_time_secs;
  uint32_t n_recv_errors;
};

struct NeighbourInfo {
  mesh::Identity id;
  uint32_t advert_timestamp;
  uint32_t heard_timestamp;
  int8_t snr; // multiplied by 4, user should divide to get float value
};

#ifndef FIRMWARE_BUILD_DATE
  #define FIRMWARE_BUILD_DATE   "21 Nov 2026"
#endif

#ifndef FIRMWARE_VERSION
  #define FIRMWARE_VERSION   "v1.18.0-pces_v1.0.0"   // MeshCore v1.18.0 + PCES v1.0.0; release builds set the tag
#endif

#define FIRMWARE_ROLE "repeater"

#define PACKET_LOG_FILE  "/packet_log"

class MyMesh : public mesh::Mesh, public CommonCLICallbacks {
  FILESYSTEM* _fs;
  uint32_t last_millis;
  uint64_t uptime_millis;
  unsigned long next_local_advert, next_flood_advert;
  bool _logging;
  NodePrefs _prefs;
  ClientACL  acl;
  CommonCLI _cli;
  uint8_t reply_data[MAX_PACKET_PAYLOAD];
  uint8_t reply_path[MAX_PATH_SIZE];
  uint8_t reply_path_len;
  TransportKeyStore key_store;
  RegionMap region_map, temp_map;
  RegionEntry* load_stack[8];
  RegionEntry* recv_pkt_region;
  TransportKey default_scope;
  RateLimiter discover_limiter, anon_limiter;
  uint32_t pending_discover_tag;
  unsigned long pending_discover_until;
  bool region_load_active;
  unsigned long dirty_contacts_expiry;
#if MAX_NEIGHBOURS
  NeighbourInfo neighbours[MAX_NEIGHBOURS];
#endif
  LinkStats link_stats;      // PCES link statistics (docs/pces/link-stats_protocol_spec.md)
  bool link_stats_on;
  LoadStats load_stats;      // PCES channel load (docs/pces/load_protocol_spec.md)
  bool load_on;
  bool tx_led_on;            // CLI "set txled": blink the TX LED while transmitting
  AirtimeReserve airtime_reserve;   // pces.reserve: airtime kept for region-scoped floods (docs/pces/airtime-reserve_protocol_spec.md)
  uint8_t reserve_pct;       // 0 (off, the default) to 100
  SourceFairness source_fairness;   // the reserve's per-source figures: heavy sources give way first
  bool reserve_fair_on;      // pces.reserve.fair: the heavy-sources-first stage (default on)
  bool reserve_persist_on;   // pces.reserve.throttle: persistent sources held to a share of the hour (default on)
  uint32_t reserve_hour_held;   // floods dropped for being over their share of the hour, since the restart or `clear stats`
  BridgeGuard bridge_guard;  // pces.bridge: floods bridged in from far away are not relayed (docs/pces/bridge-guard_protocol_spec.md)
  bool bridge_on;            // default off
  const mesh::Packet* bridge_far_advert;   // the advert onAdvertRecv just found far: not forwarded
  PathHashFilter min_hash;   // minhash: floods with smaller path hashes not relayed
  PcesMeshTables* pces_tables;   // the tables passed in (main.cpp): the stock seen-table plus the tail guard
  ChannelGuard chan_guard;   // phycrcfix.chan: damaged group texts on known channels aren't relayed (docs/pces/packet-guard_protocol_spec.md)
  FloodPrune flood_prune;   // prune: floods from listed neighbors aren't relayed (docs/pces/flood-prune_protocol_spec.md)
  PruneServer prune_server;  // the PCES server the prune list is asked from (the first one heard)
  uint8_t prune_server_secret[PUB_KEY_SIZE];   // shared with the pinned server, for its answers
  StandbyWatch standby;      // pces.standby: floods relayed only when the primary fails (docs/pces/standby_protocol_spec.md)
  unsigned long next_standby_margin;   // millis of the next margin update from link stats
  bool tx_led_switchable;    // false on boards without setTxLedEnabled()
  uint8_t ota_pref_byte;     // the prefs file's firmware-updates byte, kept as read (loadLinkStatsPref)
  unsigned long next_busy_sample;   // millis of the next busy-share reading
  unsigned long last_load_tick;     // millis of the last once-a-second load update
#if defined(PCES_OTA)
  PcesOta pces_ota;          // PCES firmware updates over the mesh (docs/pces/ota_protocol_spec.md)
  bool pces_ota_on;
  PcesOtaSelf pces_ota_self;
#if defined(NRF52_PLATFORM)
  mesh::ota::OtaStoreFlashNrf52 ota_store;   // the staged .mota below the file system, for the bootloader
#else
  mesh::ota::OtaStoreFlashEsp32 ota_store;   // the staged .mota in the inactive A/B slot
#endif
  mesh::ota::SignerAllowlist ota_signers;
  mesh::ota::ApplyState ota_apply_state;
  bool ota_reboot_pending;
  unsigned long ota_reboot_at, ota_reboot_latest;
  unsigned long ota_verify_deadline;   // pending verify: millis after which the new image rolls back
  unsigned long ota_verify_advert_at;  // pending verify: when the next self-check flood advert goes (0: none)
  uint8_t ota_verify_sig[8];           // the start of that advert's signature, to know a relayed copy of it
  bool ota_verify_sig_set;
  const char* ota_confirmed_by;        // how this boot's new image was confirmed (`ota status`), or NULL
#endif
  CayenneLPP telemetry;
  unsigned long set_radio_at, revert_radio_at;
  float pending_freq;
  float pending_bw;
  uint8_t pending_sf;
  uint8_t pending_cr;
  int  matching_peer_indexes[MAX_CLIENTS + 1];   // + the prune server (PRUNE_SERVER_PEER)
#if defined(WITH_RS232_BRIDGE)
  RS232Bridge bridge;
#elif defined(WITH_ESPNOW_BRIDGE)
  ESPNowBridge bridge;
#endif

  void putNeighbour(const mesh::Identity& id, uint32_t timestamp, float snr);
  uint8_t handleLoginReq(const mesh::Identity& sender, const uint8_t* secret, uint32_t sender_timestamp, const uint8_t* data, bool is_flood);
  uint8_t handleAnonRegionsReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  uint8_t handleAnonOwnerReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  uint8_t handleAnonClockReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data);
  uint8_t handleAnonLinkStatsReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data, size_t len);
  bool resolveNeighbour(const uint8_t* hash, uint8_t len, uint8_t* key4);
  static void describeFloodSource(const mesh::Packet* packet, FairSource* source);
  void sampleLinkStats(const mesh::Packet* pkt);
  void watchStandby(const mesh::Packet* pkt);
  void updateStandbyMargin();
  void formatStandby(char* reply);
  // Packet guard (phycrcfix.tail, phycrcfix.chan; docs/pces/packet-guard_protocol_spec.md)
  PcesMeshTables* pcesTables() const { return pces_tables; }
  void loadGuardChannels();
  void saveGuardChannels();
  void setGuardChannels(char names[][CHAN_NAME_MAX], int n);
  ChannelVerdict checkGroupText(const mesh::Packet* packet);
  bool handleGuardCommand(const char* command, char* reply);
  void loadPrune();
  void savePrune();
  void savePruneServer();
  void pinnedPruneServer();
  void sendPruneRequest();
  void handlePruneAnswer(const uint8_t* plain, size_t len);
  void formatPruneServer(char* reply);
  bool handlePruneCommand(const char* command, char* reply);
  void purgeQueuedRelay(const mesh::Packet* heard);
  void formatLinkStats(char* reply, int offset, bool serial);
  uint8_t handleAnonLoadReq(const mesh::Identity& sender, uint32_t sender_timestamp, const uint8_t* data, size_t len);
  void sampleLoad();
  // The packet pool this repeater made in its constructor (for its counters)
  StaticPoolPacketManager* pool() const { return (StaticPoolPacketManager*)_mgr; }
  void formatLoad(char* reply, bool serial);
  uint16_t pcesFeat1() const;
  void loadLinkStatsPref();
  void saveLinkStatsPref();
#if defined(PCES_OTA)
  void pcesOtaBegin();
  void pcesOtaLoop();
  void pcesOtaConfirm(const char* by);
  void pcesOtaSendVerifyAdvert();
  void pcesOtaCheckRelayed(const mesh::Packet* packet);
  void handlePcesOtaReq(mesh::Packet* packet, ClientInfo* client, const uint8_t* secret, uint32_t timestamp,
                        const uint8_t* req, size_t len);
  bool handlePcesOtaCommand(const char* command, char* reply);
#endif
  int handleRequest(ClientInfo* sender, uint32_t sender_timestamp, uint8_t* payload, size_t payload_len);
  mesh::Packet* createSelfAdvert();

  File openAppend(const char* fname);
  bool isLooped(const mesh::Packet* packet, const uint8_t max_counters[]);

protected:
  float getAirtimeBudgetFactor() const override {
    return _prefs.airtime_factor;
  }

  bool allowPacketForward(const mesh::Packet* packet) override;
  bool filterRecvFloodPacket(mesh::Packet* packet) override;
  const char* getLogDateTime() override;
  void logRxRaw(float snr, float rssi, const uint8_t raw[], int len) override;

  void logRx(mesh::Packet* pkt, int len, float score) override;
  void logTx(mesh::Packet* pkt, int len) override;
  void logTxFail(mesh::Packet* pkt, int len) override;
  int calcRxDelay(float score, uint32_t air_time) const override;

  uint32_t getRetransmitDelay(const mesh::Packet* packet) override;
  uint32_t getDirectRetransmitDelay(const mesh::Packet* packet) override;

  int getInterferenceThreshold() const override {
    return _prefs.interference_threshold;
  }
  bool getCADEnabled() const override {
    return _prefs.cad_enabled;
  }
  int getAGCResetInterval() const override {
    return ((int)_prefs.agc_reset_interval) * 4000;   // milliseconds
  }
  uint8_t getExtraAckTransmitCount() const override {
    return _prefs.multi_acks;
  }

#if ENV_INCLUDE_GPS == 1
  void applyGpsPrefs() {
    sensors.setSettingValue("gps", _prefs.gps_enabled?"1":"0");
  }
#endif

  mesh::DispatcherAction onRecvPacket(mesh::Packet* pkt) override;

  void onAnonDataRecv(mesh::Packet* packet, const uint8_t* secret, const mesh::Identity& sender, uint8_t* data, size_t len) override;
  int searchPeersByHash(const uint8_t* hash) override;
  void getPeerSharedSecret(uint8_t* dest_secret, int peer_idx) override;
  void onAdvertRecv(mesh::Packet* packet, const mesh::Identity& id, uint32_t timestamp, const uint8_t* app_data, size_t app_data_len);
  void onPeerDataRecv(mesh::Packet* packet, uint8_t type, int sender_idx, const uint8_t* secret, uint8_t* data, size_t len) override;
  bool onPeerPathRecv(mesh::Packet* packet, int sender_idx, const uint8_t* secret, uint8_t* path, uint8_t path_len, uint8_t extra_type, uint8_t* extra, uint8_t extra_len) override;
  void onControlDataRecv(mesh::Packet* packet) override;

  void sendFloodReply(mesh::Packet* packet, unsigned long delay_millis, uint8_t path_hash_size);

public:
  MyMesh(mesh::MainBoard& board, mesh::Radio& radio, mesh::MillisecondClock& ms, mesh::RNG& rng, mesh::RTCClock& rtc, mesh::MeshTables& tables);

  void begin(FILESYSTEM* fs);
  void sendNodeDiscoverReq();
  const char* getFirmwareVer() override { return FIRMWARE_VERSION; }
  const char* getBuildDate() override { return FIRMWARE_BUILD_DATE; }
  const char* getRole() override { return FIRMWARE_ROLE; }
  const char* getNodeName() { return _prefs.node_name; }
  NodePrefs* getNodePrefs() {
    return &_prefs;
  }
  bool isHiddenNode() const {
    return _prefs.advert_interval == 0 && _prefs.flood_advert_interval == 0;
  }

  void savePrefs() override {
    _cli.savePrefs(_fs);
  }

  void sendFloodScoped(const TransportKey& scope, mesh::Packet* pkt, uint32_t delay_millis, uint8_t path_hash_size);

  // CommonCLICallbacks
  void applyTempRadioParams(float freq, float bw, uint8_t sf, uint8_t cr, int timeout_mins) override;
  bool formatFileSystem() override;
  void sendSelfAdvertisement(int delay_millis, bool flood) override;
  void updateAdvertTimer() override;
  void updateFloodAdvertTimer() override;

  void setLoggingOn(bool enable) override { _logging = enable; }

  void eraseLogFile() override {
    _fs->remove(PACKET_LOG_FILE);
  }

  void dumpLogFile() override;
  void setTxPower(int8_t power_dbm) override;
  void formatNeighborsReply(char *reply) override;
  void removeNeighbor(const uint8_t* pubkey, int key_len) override;
  void formatStatsReply(char *reply) override;
  void formatRadioStatsReply(char *reply) override;
  void formatPacketStatsReply(char *reply) override;
  void startRegionsLoad() override;
  bool saveRegions() override;
  void onDefaultRegionChanged(const RegionEntry* r) override;

  mesh::LocalIdentity& getSelfId() override { return self_id; }

  void saveIdentity(const mesh::LocalIdentity& new_id) override;
  void clearStats() override;

  void handleCommand(uint32_t sender_timestamp, char* command, char* reply);
  void loop();

#if defined(WITH_BRIDGE)
  void setBridgeState(bool enable) override {
    if (enable == bridge.isRunning()) return;
    if (enable)
    {
      bridge.begin();
    }
    else 
    {
      bridge.end();
    }
  }

  void restartBridge() override {
    if (!bridge.isRunning()) return;
    bridge.end();
    bridge.begin();
  }
#endif

  // To check if there is pending work
  bool hasPendingWork() const;

  // For the display (UITask)
  void getStats(RepeaterStats& stats);
  int getRecentNeighbours(const NeighbourInfo* out[], int max);
  int getNeighbourCount() const;
  bool isLinkStatsOn() const { return link_stats_on; }
  bool isLoadOn() const { return load_on; }
#if defined(PCES_OTA)
  void formatOtaDisplay(char* state, char* boot, size_t len);
#endif

  bool setRxBoostedGain(bool enable) override;

  #if defined(USE_LR2021)
  virtual bool configSideDetectors(const uint8_t sideDetSFs[], uint8_t num, float bw) override;
  #endif

};
