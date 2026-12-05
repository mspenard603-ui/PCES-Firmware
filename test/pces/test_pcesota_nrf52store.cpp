// Host test of the real nRF52 flash store (src/helpers/ota/OtaStoreFlashNrf52.cpp) under PcesOta,
// across a reboot in the middle of a 4 KB flash page. The nRF52 flash range is mapped at its real
// addresses, so the store runs unchanged (only the flash driver is the stand-in in nrf52host/).
//   g++ -std=c++17 -DNRF52_PLATFORM -DOTA_FLASH_STORE -DMOTA_NRF52_APP_BASE_ADDR=0x27000 -I test/pces/nrf52host \
//     -I src -I src/helpers -I test/mocks -o /tmp/tn test/pces/test_pcesota_nrf52store.cpp \
//     src/helpers/ota/OtaStoreFlashNrf52.cpp src/helpers/ota/PcesOta.cpp src/helpers/ota/MerkleTree.cpp \
//     src/helpers/ota/MotaContainer.cpp src/Utils.cpp && /tmp/tn
// tank 2026-12-04: after a power cut the first block written into the page that was open lost the
// blocks already in that page, ota install passed (it checks the leaves, not the blocks), and the
// bootloader's in-place apply of the damaged delta left NH-AUBURN without an app (USB to recover).
#define PCES_OTA_TEST_NO_MAIN
#include "test_pcesota.cpp"
#include "ota/OtaStoreFlashNrf52.h"
#include "ota/OtaSelf.h"
#include <sys/mman.h>

namespace mesh {
namespace ota {
// No running image on the host: the store then places the container just under FS_START.
bool ota_self_firmware(SelfFwInfo& out) {
  out = SelfFwInfo();
  return false;
}
}
}

static const uintptr_t FLASH_LO = 0x20000;
static const uintptr_t FLASH_HI = MOTA_NRF52_FS_START;

static bool mapFlash() {
  void* p = mmap((void*)FLASH_LO, FLASH_HI - FLASH_LO, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (p != (void*)FLASH_LO) {
    printf("cannot map the nRF52 flash range on this host\n");
    return false;
  }
  memset(p, 0xFF, FLASH_HI - FLASH_LO);
  return true;
}

// Cut power after `before` blocks, then send the rest: the container in flash must be the .mota.
static void testRebootMidPage(uint32_t before) {
  memset((void*)FLASH_LO, 0xFF, FLASH_HI - FLASH_LO);
  PcesOtaSelf self = makeSelf();
  Mota m = makeMota(19 * 1024, 10, TARGET, HW, CODEC_FULL, NULL, 7);
  {
    OtaStoreFlashNrf52* store = new OtaStoreFlashNrf52();
    PcesOta rx;
    rx.begin(store, &self, ALL_CODECS);
    Station st(rx);
    st.manifest(m);
    st.leaves(m, m.leaves());
    for (uint32_t b = 0; b < before; b++) {
      st.block(m, b, m.payload());
    }
    CHECK(rx.have() == before);
    memset((void*)store, 0xA5, sizeof(*store));   // the reboot: the store's RAM is gone
    ::operator delete(store);
  }
  OtaStoreFlashNrf52* store = new OtaStoreFlashNrf52();
  PcesOta rx;
  rx.begin(store, &self, ALL_CODECS);
  Station st(rx);
  CHECK(rx.state() == PCES_OTA_LEAVES);
  CHECK(rx.have() == before);
  st.leaves(m, m.leaves());
  for (uint32_t b = before; b < m.block_count; b++) {
    st.block(m, b, m.payload());
  }
  CHECK(rx.state() == PCES_OTA_COMPLETE);
  const uint8_t* staged = store->data();
  bool same = memcmp(staged, m.bytes.data(), m.bytes.size()) == 0;
  if (!same) {
    printf("  reboot after %u blocks: the staged container differs from the .mota\n", (unsigned)before);
  }
  CHECK(same);
  MotaManifest parsed;
  CHECK(mota_parse(staged, (uint32_t)m.bytes.size(), parsed));
  CHECK(mota_check_blocks(parsed));
  delete store;
}

// The install guard: one changed payload byte is found, though the leaves and root still agree.
static void testBlockCheckFindsADamagedBlock() {
  Mota m = makeMota(19 * 1024, 10, TARGET, HW, CODEC_FULL, NULL, 8);
  MotaManifest parsed;
  CHECK(mota_parse(m.bytes.data(), (uint32_t)m.bytes.size(), parsed));
  CHECK(mota_check_root(parsed));
  CHECK(mota_check_blocks(parsed));
  std::vector<uint8_t> damaged = m.bytes;
  uint32_t payload_off = (uint32_t)(m.payload() - m.bytes.data());
  damaged[payload_off + 5 * 1024 + 17] ^= 0x01;
  CHECK(mota_parse(damaged.data(), (uint32_t)damaged.size(), parsed));
  CHECK(mota_check_root(parsed));
  CHECK(!mota_check_blocks(parsed));
}

int main() {
  if (!mapFlash()) {
    return 1;
  }
  testBlockCheckFindsADamagedBlock();
  for (uint32_t before = 1; before < 19; before++) {
    testRebootMidPage(before);
  }
  if (fails == 0) {
    printf("test_pcesota_nrf52store: all passed\n");
  }
  return fails == 0 ? 0 : 1;
}
