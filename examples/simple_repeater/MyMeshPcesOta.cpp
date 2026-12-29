// PCES firmware updates over the mesh, the repeater's side (docs/pces/ota_protocol_spec.md): requests 0x1E from an
// admin client, answered direct only; the CLI (pces.ota, ota status / image / abort / install / confirm); and
// what happens at install, which depends on the platform:
//   ESP32: the new image goes to the inactive A/B slot and boots pending verify; it rolls back by
//          itself unless an admin login over LoRa (or `ota confirm`) keeps it.
//   nRF52: one app slot. The staged in-place delta is approved and the bootloader (#2864's, with the
//          MOTABLDR marker) writes the new image over the old one. No rollback.
// Built with -D PCES_OTA and -D OTA_FLASH_STORE.
#include "MyMesh.h"

#if defined(PCES_OTA)

#if defined(ESP32_PLATFORM) && defined(OTA_FLASH_STORE)
  #define PCES_OTA_ESP32
#elif defined(NRF52_PLATFORM) && defined(OTA_FLASH_STORE)
  #define PCES_OTA_NRF52
#else
  #error "PCES_OTA is built for ESP32 or nRF52, with OTA_FLASH_STORE"
#endif

#include <helpers/ota/OtaSelf.h>
#include <helpers/ota/OtaFormat.h>

#if defined(PCES_OTA_ESP32)
  #include "esp_ota_ops.h"
#endif
#if defined(PCES_OTA_NRF52)
  #include <helpers/ota/OtaBlInfo.h>
  #include <helpers/ota/OtaFlashLayout_nrf52.h>
#endif

#ifndef SERVER_RESPONSE_DELAY
  #define SERVER_RESPONSE_DELAY 300
#endif

#define OTA_VERIFY_MINUTES      60      // ESP32: a new image not confirmed in this time rolls back
// ESP32, pending verify: the new image floods an advert this long after boot (the boot advert is only
// zero-hop), then again every OTA_VERIFY_ADVERT_EVERY_MS until confirmed. Hearing one of them relayed
// by a neighbour proves it transmits and receives, and confirms it (Mike 2026-12-08: no login needed).
#define OTA_VERIFY_ADVERT_FIRST_MS  20000UL
#define OTA_VERIFY_ADVERT_EVERY_MS  (15UL * 60UL * 1000UL)
#define OTA_VERIFY_SIG_BYTES        8
#define OTA_REBOOT_GRACE_MS     1500    // after `ota install`: time for the reply to be queued
#define OTA_REBOOT_LATEST_MS    15000   // reboot by then even if the TX queue never empties
#define OTA_MAX_REPLY           167     // MAX_PACKET_PAYLOAD - CIPHER_MAC_SIZE - (CIPHER_BLOCK_SIZE - 1)
#define OTA_CLI_REPLY_MAX       150     // longest CLI reply sent over the air

#if defined(PCES_OTA_ESP32)

// The Arduino core confirms every new image itself before setup() unless this returns true
// (cores/esp32/esp32-hal-misc.c, initArduino). Then a new image stays "pending verify": the
// bootloader boots the previous one after any reset until the image is confirmed.
extern "C" bool verifyRollbackLater() {
  return true;
}

static const uint32_t OTA_CODECS = PCES_OTA_CODEC_BIT(mesh::ota::CODEC_FULL)
                                 | PCES_OTA_CODEC_BIT(mesh::ota::CODEC_DETOOLS_SEQUENTIAL)
                                 | PCES_OTA_CODEC_BIT(mesh::ota::CODEC_DETOOLS_INPLACE)
                                 | PCES_OTA_CODEC_BIT(mesh::ota::CODEC_DETOOLS_SEQUENTIAL_LZMA);

// The codecs this image applies, as text in the image: tools/mota/make_delta.py looks for it in the
// image a delta is made from, and uses LZMA (codec 3) only when the node running that image has it.
// Keep it in step with OTA_CODECS.
const char PCES_OTA_CODECS_MARKER[] = "pces-ota-codecs=0,1,2,3";

#endif

#if defined(PCES_OTA_NRF52)

// Where the SoftDevice keeps its own size, which is the address the application starts at (Nordic
// nrf_sdm.h: SD_SIZE_GET(MBR_SIZE), the MBR being one 4 KB page).
static const uint32_t NRF_MBR_SIZE = 0x1000;
static const uint32_t NRF_SD_SIZE_OFFSET = 0x2008;

// The codes the OTA bootloader leaves in GPREGRET2 (its ota_delta.c). 0xB0 / 0xB1: nothing was
// staged and approved, an ordinary boot. 0xB8: the new image was written; 0xB9: written after a
// reset cut the write off and the next boot carried it on. 0xB2 to 0xB7, or 0x9N (detools error N),
// mean the last install did not happen.
static const uint8_t BL_RC_NO_APPLY = 0xB2;
static const uint8_t BL_RC_SUCCESS = 0xB8;
static const uint8_t BL_RC_DETOOLS_ERROR = 0x90;
static const uint8_t BL_RC_DETOOLS_MASK = 0xF0;

// The application start the SoftDevice reports on this device.
static uint32_t softDeviceAppStart() {
  const volatile uint32_t* size = (const volatile uint32_t*)(uintptr_t)(NRF_MBR_SIZE + NRF_SD_SIZE_OFFSET);
  return *size;
}

static bool bootloaderInstallFailed(uint8_t rc) {
  if ((rc & BL_RC_DETOOLS_MASK) == BL_RC_DETOOLS_ERROR) {
    return true;
  }
  return rc >= BL_RC_NO_APPLY && rc < BL_RC_SUCCESS;
}

// The codecs this node can install: an in-place delta, and only when the bootloader applies it and
// this firmware was built for the flash layout it runs on. Otherwise none, so that the manifest is
// refused before any block is sent.
static uint32_t nrf52Codecs() {
  if (softDeviceAppStart() != mesh::ota::MOTA_NRF52_APP_BASE) {
    return 0;
  }
  if (!mesh::ota::ota_bootloader_can_apply(mesh::ota::MOTA_FORMAT_VER, mesh::ota::CODEC_DETOOLS_INPLACE)) {
    return 0;
  }
  return PCES_OTA_CODEC_BIT(mesh::ota::CODEC_DETOOLS_INPLACE);
}

// For `ota status`: whether this node can install an update, and if not, why.
static const char* installerNote() {
  if (softDeviceAppStart() != mesh::ota::MOTA_NRF52_APP_BASE) {
    return "bl: built for another app start";
  }
  if (!mesh::ota::ota_bootloader_caps().present) {
    return "bl: no OTA bootloader";
  }
  if (!mesh::ota::ota_bootloader_can_apply(mesh::ota::MOTA_FORMAT_VER, mesh::ota::CODEC_DETOOLS_INPLACE)) {
    return "bl: too old";
  }
  // A bootloader that resumes a write cut off by a reset (power cut during the install) says so.
  if ((mesh::ota::ota_bootloader_caps().flags & mesh::ota::OTA_BL_FLAG_RESUME) != 0) {
    return "bl: ok, resumes";
  }
  return "bl: ok";
}

#endif

#if defined(PCES_OTA_ESP32)

#include "esp_ota_ops.h"

#if defined(PCES_OTA_SLOT)
// The app slot size this build's partition table gives (PCES_OTA_SLOT), kept in the image as text:
// make_delta reads it to size the deltas made from this image.
#define PCES_OTA_SLOT_TEXT2(x) #x
#define PCES_OTA_SLOT_TEXT(x) PCES_OTA_SLOT_TEXT2(x)
static const char PCES_OTA_SLOT_MARKER[] = "PCES_OTA_SLOT=" PCES_OTA_SLOT_TEXT(PCES_OTA_SLOT);
static const size_t PCES_OTA_SLOT_PREFIX = 14;     // strlen("PCES_OTA_SLOT=")
#endif

// For `ota status`: the A/B slots need no special bootloader. The size of the slot an update is staged
// in, and a warning when the node runs a smaller partition table than this build is made for (it was
// updated without the -merged.bin: deltas made for the new table don't fit).
static const char* installerNote() {
  static char note[96];
  const esp_partition_t* spare = esp_ota_get_next_update_partition(nullptr);
  unsigned spare_kb = 0;
  if (spare != nullptr) {
    spare_kb = (unsigned)(spare->size / 1024);
  }
  snprintf(note, sizeof(note), "slots: A/B %u KB", spare_kb);
#if defined(PCES_OTA_SLOT)
  unsigned long built_for = strtoul(PCES_OTA_SLOT_MARKER + PCES_OTA_SLOT_PREFIX, nullptr, 0);
  if (spare != nullptr && spare->size < built_for) {
    size_t used = strlen(note);
    snprintf(note + used, sizeof(note) - used, ", old table (USB -merged.bin: %lu KB)", built_for / 1024);
  }
#endif
  return note;
}

#endif

static bool parseOtaOnOff(const char* text, bool* value) {
  if (strcmp(text, "on") == 0) {
    *value = true;
    return true;
  }
  if (strcmp(text, "off") == 0) {
    *value = false;
    return true;
  }
  return false;
}

// A packed version as text. PCES releases (vX.Y.Z-pces_vA.B.C: MeshCore X.Y.Z, PCES additions A.B.C)
// use their own layout, X 4 bits | Y 6 | Z 6 | A 4 | B 6 | C 6, told apart from MeshCore's
// MAJOR<<24 | MINOR<<16 | PATCH<<8 | pre by its top 4 bits (MeshCore's are 0 while MAJOR < 16).
// "1.18.0-pces_v1.2.3" or "1.18.0"; "?" when unknown (0). `out` holds at least VERSION_TEXT_MAX.
#define VERSION_TEXT_MAX 32

static void formatVersion(char* out, uint32_t packed) {
  if (packed == 0) {
    strcpy(out, "?");
    return;
  }
  if ((packed >> 28) != 0) {
    unsigned x = (packed >> 28) & 0x0F;
    unsigned y = (packed >> 22) & 0x3F;
    unsigned z = (packed >> 16) & 0x3F;
    unsigned a = (packed >> 12) & 0x0F;
    unsigned b = (packed >> 6) & 0x3F;
    unsigned c = packed & 0x3F;
    snprintf(out, VERSION_TEXT_MAX, "%u.%u.%u-pces_v%u.%u.%u", x, y, z, a, b, c);
    return;
  }
  mesh::ota::FwVersion v = mesh::ota::FwVersion::unpack(packed);
  snprintf(out, VERSION_TEXT_MAX, "%u.%u.%u", (unsigned)v.major, (unsigned)v.minor, (unsigned)v.patch);
}

// For `ota image`: the identity of the running image, as a delta for it must name it. A .mota is
// built from one exact image, so the body hash (not the version) is what a sender matches.
static void formatImage(char* out, const mesh::ota::SelfFwInfo& fw) {
  if (!fw.valid) {
    strcpy(out, "Err - this image has no EndF trailer (not an OTA build)");
    return;
  }
  char version[VERSION_TEXT_MAX];
  formatVersion(version, fw.fw_version);
  char hash[2 * sizeof(fw.body_hash) + 1];
  for (size_t i = 0; i < sizeof(fw.body_hash); i++) {
    sprintf(&hash[2 * i], "%02x", (unsigned)fw.body_hash[i]);
  }
  const char* board = fw.hw_id;
  if (board[0] == 0) {
    board = "?";
  }
  snprintf(out, OTA_CLI_REPLY_MAX, "%s %s target %08lx body %s len %lu", board, version,
           (unsigned long)fw.target_id, hash, (unsigned long)fw.body_len);
}

static void formatBoot(char* out, const PcesOtaSelf& self) {
  if (self.boot_state == PCES_OTA_BOOT_PENDING) {
    sprintf(out, "pending verify, %u min left", (unsigned)self.minutes_left);
  } else if (self.boot_state == PCES_OTA_BOOT_ROLLED_BACK) {
    strcpy(out, "last update rolled back");
  } else if (self.boot_state == PCES_OTA_BOOT_INSTALL_FAILED) {
    strcpy(out, "last install failed");
  } else {
    strcpy(out, "normal");
  }
}

// For the display: the update's state ("off", "idle", "12/32 blocks", "complete") and the boot
// state, each short enough for one line after a label.
void MyMesh::formatOtaDisplay(char* state, char* boot, size_t len) {
  if (!pces_ota_on) {
    snprintf(state, len, "off");
  } else if (pces_ota.state() == PCES_OTA_RECEIVING) {
    snprintf(state, len, "%u/%u blocks", (unsigned)pces_ota.have(), (unsigned)pces_ota.blockCount());
  } else {
    snprintf(state, len, "%s", PcesOta::stateName(pces_ota.state()));
  }
  if (pces_ota_self.boot_state == PCES_OTA_BOOT_PENDING) {
    snprintf(boot, len, "verify: %u min", (unsigned)pces_ota_self.minutes_left);
  } else if (pces_ota_self.boot_state == PCES_OTA_BOOT_ROLLED_BACK) {
    snprintf(boot, len, "rolled back");
  } else if (pces_ota_self.boot_state == PCES_OTA_BOOT_INSTALL_FAILED) {
    snprintf(boot, len, "install failed");
  } else {
    snprintf(boot, len, "normal");
  }
}

#if defined(PCES_OTA_ESP32)

void MyMesh::pcesOtaBegin() {
  // A reference, so the linker keeps the codecs marker in the image.
  const char* volatile marker = PCES_OTA_CODECS_MARKER;
  (void)marker;
  pces_ota_self.fw = mesh::ota::SelfFwInfo();
  mesh::ota::ota_self_firmware(pces_ota_self.fw);
  pces_ota_self.boot_state = PCES_OTA_BOOT_NORMAL;
  pces_ota_self.minutes_left = 0;

  const esp_partition_t* running = esp_ota_get_running_partition();
  esp_ota_img_states_t state;
  bool pending = running != NULL && esp_ota_get_state_partition(running, &state) == ESP_OK
                 && state == ESP_OTA_IMG_PENDING_VERIFY;
  if (pending) {
    // A hung loop must reset (and so roll back) too: the task watchdog doesn't watch loopTask otherwise.
    pces_ota_self.boot_state = PCES_OTA_BOOT_PENDING;
    pces_ota_self.minutes_left = OTA_VERIFY_MINUTES;
    ota_verify_deadline = futureMillis((unsigned long)OTA_VERIFY_MINUTES * 60000UL);
    ota_verify_advert_at = futureMillis(OTA_VERIFY_ADVERT_FIRST_MS);
    enableLoopWDT();
    // The spare slot now holds the image this one replaced, kept for a rollback, and nothing else: a
    // .mota left there from an earlier update would show in `ota status` as staged, and a plain
    // `ota install` would try it.
    ota_store.discard_staged();
  } else if (esp_ota_get_last_invalid_partition() != NULL) {
    pces_ota_self.boot_state = PCES_OTA_BOOT_ROLLED_BACK;
    // The rolled-back update's .mota is still staged above the image it made: a plain `ota install`
    // would install that image again. Drop it; a transfer started since (its image not in the slot) stays.
    if (ota_store.reopen() && ota_store.staged_image_in_slot()) {
      ota_store.discard_staged();
    }
  }

  pces_ota.begin(&ota_store, &pces_ota_self, OTA_CODECS);
}

// The new image transmits and receives (its advert came back relayed) or can be reached by its
// operator (an admin login): keep it.
void MyMesh::pcesOtaConfirm(const char* by) {
  if (pces_ota_self.boot_state != PCES_OTA_BOOT_PENDING) {
    return;
  }
  esp_ota_mark_app_valid_cancel_rollback();
  disableLoopWDT();
  ota_verify_deadline = 0;
  ota_verify_advert_at = 0;
  ota_confirmed_by = by;
  pces_ota_self.boot_state = PCES_OTA_BOOT_NORMAL;
  pces_ota_self.minutes_left = 0;
}

// The install decodes and hashes a whole image, all CPU work. A board that runs its CPU slow to save
// power (ESP32_CPU_FREQ: the Heltec V3 at 80 MHz) takes three times as long as one at 240 MHz, and the
// answer to `ota install` then came after the station had stopped waiting for it (V3, 2026-12-09).
// So the install runs at full speed, and the board's own speed is restored after it.
static const uint32_t OTA_INSTALL_CPU_MHZ = 240;

// Checks the complete staged firmware and arms it for the next boot. False with the reason in msg.
static bool installStaged(mesh::ota::OtaStoreFlashEsp32& store, const mesh::ota::SignerAllowlist& signers,
                          mesh::ota::ApplyState& state, char* msg) {
  uint32_t board_mhz = getCpuFrequencyMhz();
  if (board_mhz < OTA_INSTALL_CPU_MHZ) {
    setCpuFrequencyMhz(OTA_INSTALL_CPU_MHZ);
  }
  unsigned long started = millis();
  bool ok = mesh::ota::ota_apply_detools_mota(store, signers, state, msg);
  unsigned long took_ms = millis() - started;
  if (getCpuFrequencyMhz() != board_mhz) {
    setCpuFrequencyMhz(board_mhz);
  }
  Serial.printf("OTA install: %lu ms at %u MHz (board %u MHz)\n", took_ms, (unsigned)OTA_INSTALL_CPU_MHZ,
                (unsigned)board_mhz);
  return ok;
}

#endif

#if defined(PCES_OTA_NRF52)

void MyMesh::pcesOtaBegin() {
  pces_ota_self.fw = mesh::ota::SelfFwInfo();
  mesh::ota::ota_self_firmware(pces_ota_self.fw);
  pces_ota_self.boot_state = PCES_OTA_BOOT_NORMAL;
  pces_ota_self.minutes_left = 0;

  // Only meaningful with the OTA bootloader, which writes the code on every boot.
  if (mesh::ota::ota_bootloader_caps().present && bootloaderInstallFailed(mesh::ota::ota_bootloader_last_rc())) {
    pces_ota_self.boot_state = PCES_OTA_BOOT_INSTALL_FAILED;
  }

  pces_ota.begin(&ota_store, &pces_ota_self, nrf52Codecs());
}

// Nothing to confirm: the bootloader has already written the new image over the old one.
void MyMesh::pcesOtaConfirm(const char* by) {
  (void)by;
}

// Checks the complete staged delta and marks it approved; the bootloader applies it at the next
// boot (ota_reboot_to_apply). False with the reason in msg.
static bool installStaged(mesh::ota::OtaStoreFlashNrf52& store, const mesh::ota::SignerAllowlist& signers,
                          mesh::ota::ApplyState& state, char* msg) {
  return mesh::ota::ota_apply_mota_nrf52(store.data(), store.staged_size(), signers, state, msg);
}

#endif

// Pending verify: a flood advert whose signature is kept, to know a copy relayed back by a neighbour.
void MyMesh::pcesOtaSendVerifyAdvert() {
  mesh::Packet* pkt = createSelfAdvert();
  if (pkt == NULL) {
    return;
  }
  // The advert's payload: public key, timestamp (4), signature.
  memcpy(ota_verify_sig, &pkt->payload[PUB_KEY_SIZE + 4], OTA_VERIFY_SIG_BYTES);
  ota_verify_sig_set = true;
  sendFloodScoped(default_scope, pkt, 0, _prefs.path_hash_mode + 1);
}

// A flood packet heard while pending verify: our own latest verify advert, relayed (one hop or more),
// confirms the new image.
void MyMesh::pcesOtaCheckRelayed(const mesh::Packet* packet) {
  if (pces_ota_self.boot_state != PCES_OTA_BOOT_PENDING || !ota_verify_sig_set) {
    return;
  }
  if (packet->getPayloadType() != PAYLOAD_TYPE_ADVERT || packet->getPathHashCount() == 0) {
    return;
  }
  if (packet->payload_len < PUB_KEY_SIZE + 4 + SIGNATURE_SIZE) {
    return;
  }
  if (memcmp(packet->payload, self_id.pub_key, PUB_KEY_SIZE) != 0) {
    return;
  }
  if (memcmp(&packet->payload[PUB_KEY_SIZE + 4], ota_verify_sig, OTA_VERIFY_SIG_BYTES) != 0) {
    return;
  }
  pcesOtaConfirm("own advert relayed");
}

void MyMesh::pcesOtaLoop() {
#if defined(PCES_OTA_ESP32)
  if (ota_verify_deadline != 0) {
    if (millisHasNowPassed(ota_verify_deadline)) {
      esp_ota_mark_app_invalid_rollback_and_reboot();   // does not return
    }
    if (ota_verify_advert_at != 0 && millisHasNowPassed(ota_verify_advert_at)) {
      pcesOtaSendVerifyAdvert();
      ota_verify_advert_at = futureMillis(OTA_VERIFY_ADVERT_EVERY_MS);
    }
    long left_ms = (long)(ota_verify_deadline - _ms->getMillis());
    pces_ota_self.minutes_left = (uint8_t)((left_ms + 59999L) / 60000L);
  }
#endif
  if (ota_reboot_pending && millisHasNowPassed(ota_reboot_at)) {
    if (_mgr->getOutboundTotal() == 0 || millisHasNowPassed(ota_reboot_latest)) {
      mesh::ota::ota_reboot_to_apply();   // does not return
    }
  }
}

// Request 0x1E. Answered only when switched on, from an admin, received direct, with a route back
// stored: anything else would make the answer flood. No answer at all otherwise.
void MyMesh::handlePcesOtaReq(mesh::Packet* packet, ClientInfo* client, const uint8_t* secret,
                              uint32_t timestamp, const uint8_t* req, size_t len) {
  if (!pces_ota_on || !client->isAdmin()) {
    return;
  }
  if (packet->isRouteFlood() || client->out_path_len == OUT_PATH_UNKNOWN) {
    return;
  }
  if (timestamp <= client->last_timestamp) {
    return;   // replay
  }
  // Advanced here, not after an answer: most DATA requests get none.
  client->last_timestamp = timestamp;
  client->last_activity = getRTCClock()->getCurrentTime();

  memcpy(reply_data, &timestamp, 4);   // the tag
  int n = pces_ota.handle(req, len, &reply_data[4], OTA_MAX_REPLY - 4);
  if (n <= 0) {
    return;
  }
  mesh::Packet* reply = createDatagram(PAYLOAD_TYPE_RESPONSE, client->id, secret, reply_data, 4 + n);
  if (reply) {
    sendDirect(reply, client->out_path, client->out_path_len, SERVER_RESPONSE_DELAY);
  }
}

bool MyMesh::handlePcesOtaCommand(const char* command, char* reply) {
  if (strcmp(command, "get pces.ota") == 0) {
    sprintf(reply, "> %s", pces_ota_on ? "on" : "off");
    return true;
  }
  if (memcmp(command, "set pces.ota ", 13) == 0) {
    bool on;
    if (parseOtaOnOff(&command[13], &on)) {
      pces_ota_on = on;
      saveLinkStatsPref();
      strcpy(reply, "OK - advert marker from the next advert");
    } else {
      strcpy(reply, "Err - on or off");
    }
    return true;
  }
  if (strcmp(command, "ota status") == 0) {
    char staged[VERSION_TEXT_MAX];
    char boot[64];
    formatVersion(staged, pces_ota.fwVersion());
    formatBoot(boot, pces_ota_self);
    if (pces_ota_self.boot_state == PCES_OTA_BOOT_NORMAL && ota_confirmed_by != NULL) {
      // This boot's new image was confirmed: say how ("normal, confirmed by own advert relayed").
      size_t used = strlen(boot);
      snprintf(boot + used, sizeof(boot) - used, ", confirmed by %s", ota_confirmed_by);
    }
    const uint8_t* mid = pces_ota.mid();
    if (pces_ota.state() == PCES_OTA_IDLE) {
      snprintf(reply, OTA_CLI_REPLY_MAX, "ota %s, idle; boot %s; %s", pces_ota_on ? "on" : "off", boot,
               installerNote());
    } else {
      snprintf(reply, OTA_CLI_REPLY_MAX, "ota %s, %s %u/%u blocks, leaves %u, drops %u, %02X%02X%02X%02X %s %s; boot %s; %s",
               pces_ota_on ? "on" : "off", PcesOta::stateName(pces_ota.state()),
               (unsigned)pces_ota.have(), (unsigned)pces_ota.blockCount(), (unsigned)pces_ota.leavesHave(),
               (unsigned)pces_ota.drops(), mid[0], mid[1], mid[2], mid[3], staged,
               pces_ota.isFull() ? "full" : "delta", boot, installerNote());
    }
    return true;
  }
  if (strcmp(command, "ota image") == 0) {
    formatImage(reply, pces_ota_self.fw);
    return true;
  }
  if (strcmp(command, "ota abort") == 0) {
    pces_ota.abort();
    strcpy(reply, "OK - staged firmware dropped");
    return true;
  }
  if (strcmp(command, "ota confirm") == 0) {
    if (pces_ota_self.boot_state != PCES_OTA_BOOT_PENDING) {
      strcpy(reply, "Err - nothing pending verify");
    } else {
      pcesOtaConfirm("ota confirm");
      strcpy(reply, "OK - image confirmed");
    }
    return true;
  }
  if (strcmp(command, "ota install") == 0) {
    if (ota_reboot_pending) {
      strcpy(reply, "Err - already installing");
      return true;
    }
    if (pces_ota.state() != PCES_OTA_COMPLETE) {
      sprintf(reply, "Err - nothing complete staged (%s)", PcesOta::stateName(pces_ota.state()));
      return true;
    }
    char msg[160];
    msg[0] = 0;
    bool ok = installStaged(ota_store, ota_signers, ota_apply_state, msg);
    if (!ok) {
      snprintf(reply, OTA_CLI_REPLY_MAX, "Err - %s", msg);
      return true;
    }
    ota_reboot_pending = true;
    ota_reboot_at = futureMillis(OTA_REBOOT_GRACE_MS);
    ota_reboot_latest = futureMillis(OTA_REBOOT_LATEST_MS);
#if defined(PCES_OTA_ESP32)
    // Kept once an admin logs in or its own advert comes back relayed, within the hour.
    snprintf(reply, OTA_CLI_REPLY_MAX, "OK - %s; kept on admin login or own advert relayed (%u min)",
             msg, (unsigned)OTA_VERIFY_MINUTES);
#else
    strcpy(reply, "OK - verified; the bootloader writes it at this reboot (no rollback)");
#endif
    return true;
  }
  return false;
}

#endif
