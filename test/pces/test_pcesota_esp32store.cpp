// Host test of the real ESP32 flash store (src/helpers/ota/OtaStoreFlashEsp32.cpp) under PcesOta,
// across a power cut in the middle of a transfer. The OTA slot is RAM with NOR flash rules (only the
// partition API is the stand-in in esp32host/).
//   g++ -std=c++17 -DESP32_PLATFORM -DOTA_FLASH_STORE -I test/pces/esp32host \
//     -I src -I src/helpers -I test/mocks -o /tmp/te test/pces/test_pcesota_esp32store.cpp \
//     src/helpers/ota/OtaStoreFlashEsp32.cpp src/helpers/ota/PcesOta.cpp src/helpers/ota/MerkleTree.cpp \
//     src/helpers/ota/MotaContainer.cpp src/Utils.cpp && /tmp/te
#define PCES_OTA_TEST_NO_MAIN
#include "test_pcesota.cpp"
#include "ota/OtaStoreFlashEsp32.h"
#include "esp_ota_ops.h"

static const uint32_t SECTOR = 4096;
static const uint32_t SLOT_SIZE = 0x140000;   // a Station G3 / Heltec V4 app slot
static std::vector<uint8_t> slot_flash(SLOT_SIZE, 0xFF);
static esp_partition_t slot = { 0x150000, SLOT_SIZE };
static uint32_t bad_writes = 0;

esp_err_t esp_partition_read(const esp_partition_t* part, size_t offset, void* dst, size_t len) {
  if (part != &slot || offset + len > SLOT_SIZE) {
    return ESP_FAIL;
  }
  memcpy(dst, &slot_flash[offset], len);
  return ESP_OK;
}

esp_err_t esp_partition_write(const esp_partition_t* part, size_t offset, const void* src, size_t len) {
  if (part != &slot || offset + len > SLOT_SIZE) {
    return ESP_FAIL;
  }
  const uint8_t* s = (const uint8_t*)src;
  for (size_t i = 0; i < len; i++) {
    // NOR flash: a write can clear bits only; setting one back needs an erase.
    if ((slot_flash[offset + i] & s[i]) != s[i]) {
      bad_writes++;
    }
    slot_flash[offset + i] &= s[i];
  }
  return ESP_OK;
}

esp_err_t esp_partition_erase_range(const esp_partition_t* part, size_t offset, size_t len) {
  if (part != &slot || offset % SECTOR != 0 || len % SECTOR != 0 || offset + len > SLOT_SIZE) {
    return ESP_FAIL;
  }
  memset(&slot_flash[offset], 0xFF, len);
  return ESP_OK;
}

const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) {
  return &slot;
}

// A container from an earlier update left in the slot, as an install leaves it: staged bottom-aligned,
// its header at a sector start. Its base is another firmware, so it can't be adopted.
static void leaveOldContainer(uint32_t payload_size) {
  uint8_t other_base[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
  Mota old = makeMota(payload_size, 10, TARGET, HW, CODEC_DETOOLS_SEQUENTIAL, other_base, 23);
  uint32_t start = (SLOT_SIZE - (uint32_t)old.bytes.size()) / SECTOR * SECTOR;
  memcpy(&slot_flash[start], old.bytes.data(), old.bytes.size());
}

// Cut power after `before` blocks, then send the rest: the container in the slot must be the .mota.
static void testPowerCut(uint8_t codec, uint32_t payload_size, uint32_t before, uint32_t old_payload_size) {
  std::fill(slot_flash.begin(), slot_flash.end(), 0xFF);
  if (old_payload_size > 0) {
    leaveOldContainer(old_payload_size);
  }
  bad_writes = 0;
  PcesOtaSelf self = makeSelf();
  const uint8_t* base = codec == CODEC_FULL ? NULL : self.fw.body_hash;
  Mota m = makeMota(payload_size, 10, TARGET, HW, codec, base, 11);
  {
    OtaStoreFlashEsp32* store = new OtaStoreFlashEsp32();
    PcesOta rx;
    rx.begin(store, &self, ALL_CODECS);
    Station st(rx);
    st.manifest(m);
    st.leaves(m, m.leaves());
    for (uint32_t b = 0; b < before; b++) {
      st.block(m, b, m.payload());
    }
    CHECK(rx.have() == before);
    // The power cut: the store's RAM is gone, only the slot remains. (Not deleted: no destructor runs.)
  }
  OtaStoreFlashEsp32* store = new OtaStoreFlashEsp32();
  PcesOta rx;
  rx.begin(store, &self, ALL_CODECS);
  Station st(rx);
  bool adopted = rx.state() == PCES_OTA_LEAVES && rx.have() == before;
  if (!adopted) {
    printf("  %u B, cut after %u blocks, old container %u B: after the reboot state %s, %u blocks\n",
           (unsigned)payload_size, (unsigned)before, (unsigned)old_payload_size,
           PcesOta::stateName(rx.state()), (unsigned)rx.have());
  }
  CHECK(adopted);
  if (!adopted) {
    st.manifest(m);
  }
  st.leaves(m, m.leaves());
  for (uint32_t b = before; b < m.block_count; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  std::vector<uint8_t> staged(m.bytes.size());
  CHECK(store->read(0, staged.data(), (uint32_t)staged.size()));
  bool same = staged == m.bytes;
  if (!same) {
    for (size_t i = 0; i < staged.size(); i++) {
      if (staged[i] != m.bytes[i]) {
        printf("  %u B, cut after %u blocks, old container %u B: staged byte %u of %u differs\n",
               (unsigned)payload_size, (unsigned)before, (unsigned)old_payload_size, (unsigned)i,
               (unsigned)staged.size());
        break;
      }
    }
  }
  CHECK(same);
  CHECK(bad_writes == 0);
  delete store;
}

// Send a whole .mota into the slot, as Commsol does.
static void stageWhole(const Mota& m, const PcesOtaSelf& self) {
  OtaStoreFlashEsp32* store = new OtaStoreFlashEsp32();
  PcesOta rx;
  rx.begin(store, &self, ALL_CODECS);
  Station st(rx);
  st.manifest(m);
  st.leaves(m, m.leaves());
  for (uint32_t b = 0; b < m.block_count; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  delete store;
}

// The fake .mota's image is its payload (image_hash = SHA-256 of the payload, image_size = payload size).
static void writeImageAtSlotStart(const Mota& m) {
  memcpy(&slot_flash[0], m.payload(), m.payload_size);
}

// After an install the container stays in the slot above the image it made. Its image is found there,
// and discard_staged() drops it (and an older one) without touching the image.
static void testDiscardAfterInstall(uint8_t codec, uint32_t old_payload_size) {
  std::fill(slot_flash.begin(), slot_flash.end(), 0xFF);
  if (old_payload_size > 0) {
    leaveOldContainer(old_payload_size);
  }
  PcesOtaSelf self = makeSelf();
  const uint8_t* base = codec == CODEC_FULL ? NULL : self.fw.body_hash;
  Mota m = makeMota(9 * 1024 + 300, 10, TARGET, HW, codec, base, 31);
  stageWhole(m, self);

  OtaStoreFlashEsp32 store;
  CHECK(store.reopen());
  if (codec != CODEC_FULL) {
    // A delta is decoded at install: until then the slot doesn't hold its image.
    CHECK(!store.staged_image_in_slot());
    writeImageAtSlotStart(m);
    CHECK(store.reopen());
  }
  CHECK(store.staged_image_in_slot());

  std::vector<uint8_t> image(slot_flash.begin(), slot_flash.begin() + m.payload_size);
  CHECK(store.discard_staged());
  CHECK(std::equal(image.begin(), image.end(), slot_flash.begin()));

  OtaStoreFlashEsp32 after;
  CHECK(!after.reopen());
  PcesOta rx;
  rx.begin(&after, &self, ALL_CODECS);
  CHECK(rx.state() == PCES_OTA_IDLE);
}

// A transfer in progress (its image not in the slot) is not taken for a spent one.
static void testPartialIsNotSpent() {
  std::fill(slot_flash.begin(), slot_flash.end(), 0xFF);
  PcesOtaSelf self = makeSelf();
  Mota m = makeMota(9 * 1024 + 300, 10, TARGET, HW, CODEC_FULL, NULL, 32);
  {
    OtaStoreFlashEsp32* store = new OtaStoreFlashEsp32();
    PcesOta rx;
    rx.begin(store, &self, ALL_CODECS);
    Station st(rx);
    st.manifest(m);
    st.leaves(m, m.leaves());
    for (uint32_t b = 0; b < 4; b++) {
      st.block(m, b, m.payload());
    }
  }
  OtaStoreFlashEsp32 store;
  CHECK(store.reopen());
  CHECK(!store.staged_image_in_slot());
}

int main() {
  testDiscardAfterInstall(CODEC_DETOOLS_SEQUENTIAL, 0);
  testDiscardAfterInstall(CODEC_DETOOLS_SEQUENTIAL, 2 * 1024);
  testDiscardAfterInstall(CODEC_FULL, 0);
  testDiscardAfterInstall(CODEC_FULL, 30 * 1024);
  testPartialIsNotSpent();

  // 15 blocks of 1 KB like the G3's v1.1.3 -> v1.1.5 delta, and a few other sizes.
  const uint32_t sizes[] = { 14 * 1024 + 300, 3000, 9 * 1024, 40 * 1024 + 7 };
  // An earlier update's container left in the slot: none, smaller, larger.
  const uint32_t old_sizes[] = { 0, 2 * 1024, 5 * 1024 + 100, 30 * 1024 };
  for (uint32_t size : sizes) {
    uint32_t blocks = (size + 1023) / 1024;
    for (uint32_t old_size : old_sizes) {
      for (uint32_t before = 1; before < blocks; before++) {
        testPowerCut(CODEC_DETOOLS_SEQUENTIAL, size, before, old_size);
        testPowerCut(CODEC_FULL, size, before, old_size);
      }
    }
  }
  if (fails == 0) {
    printf("test_pcesota_esp32store: all passed\n");
  }
  return fails == 0 ? 0 : 1;
}
