#include "UITask.h"
#include "target.h"
#include <Arduino.h>
#include <helpers/CommonCLI.h>
#include "MyMesh.h"

#ifndef USER_BTN_PRESSED
#define USER_BTN_PRESSED LOW
#endif

#define AUTO_OFF_MILLIS      20000  // 20 seconds after a button press
#define BOOT_AUTO_OFF_MILLIS 60000  // 1 minute after boot, to read the pages without pressing the button
#define BOOT_SCREEN_MILLIS   4000   // 4 seconds

#define POWEROFF_DELAY 3000

// The status pages, in the order the user button steps through them.
#define PAGE_NODE        0
#define PAGE_RADIO       1
#define PAGE_PACKETS     2
#define PAGE_NEIGHBOURS  3
#define PAGE_PCES        4
#define PAGE_COUNT       5

#define TITLE_HEIGHT     11   // the title row and the rule under it
#define LINE_HEIGHT      10
#define LINE_CHARS       21   // 128 px / 6 px per character at text size 1
#define NEIGHBOUR_LINES  4    // neighbours listed under the title (and the count)

static const char* TAGLINE = "powered by PCES";

// 'meshcore', 128x13px
static const uint8_t meshcore_logo [] PROGMEM = {
    0x3c, 0x01, 0xe3, 0xff, 0xc7, 0xff, 0x8f, 0x03, 0x87, 0xfe, 0x1f, 0xfe, 0x1f, 0xfe, 0x1f, 0xfe, 
    0x3c, 0x03, 0xe3, 0xff, 0xc7, 0xff, 0x8e, 0x03, 0x8f, 0xfe, 0x3f, 0xfe, 0x1f, 0xff, 0x1f, 0xfe, 
    0x3e, 0x03, 0xc3, 0xff, 0x8f, 0xff, 0x0e, 0x07, 0x8f, 0xfe, 0x7f, 0xfe, 0x1f, 0xff, 0x1f, 0xfc, 
    0x3e, 0x07, 0xc7, 0x80, 0x0e, 0x00, 0x0e, 0x07, 0x9e, 0x00, 0x78, 0x0e, 0x3c, 0x0f, 0x1c, 0x00, 
    0x3e, 0x0f, 0xc7, 0x80, 0x1e, 0x00, 0x0e, 0x07, 0x1e, 0x00, 0x70, 0x0e, 0x38, 0x0f, 0x3c, 0x00, 
    0x7f, 0x0f, 0xc7, 0xfe, 0x1f, 0xfc, 0x1f, 0xff, 0x1c, 0x00, 0x70, 0x0e, 0x38, 0x0e, 0x3f, 0xf8, 
    0x7f, 0x1f, 0xc7, 0xfe, 0x0f, 0xff, 0x1f, 0xff, 0x1c, 0x00, 0xf0, 0x0e, 0x38, 0x0e, 0x3f, 0xf8, 
    0x7f, 0x3f, 0xc7, 0xfe, 0x0f, 0xff, 0x1f, 0xff, 0x1c, 0x00, 0xf0, 0x1e, 0x3f, 0xfe, 0x3f, 0xf0, 
    0x77, 0x3b, 0x87, 0x00, 0x00, 0x07, 0x1c, 0x0f, 0x3c, 0x00, 0xe0, 0x1c, 0x7f, 0xfc, 0x38, 0x00, 
    0x77, 0xfb, 0x8f, 0x00, 0x00, 0x07, 0x1c, 0x0f, 0x3c, 0x00, 0xe0, 0x1c, 0x7f, 0xf8, 0x38, 0x00, 
    0x73, 0xf3, 0x8f, 0xff, 0x0f, 0xff, 0x1c, 0x0e, 0x3f, 0xf8, 0xff, 0xfc, 0x70, 0x78, 0x7f, 0xf8, 
    0xe3, 0xe3, 0x8f, 0xff, 0x1f, 0xfe, 0x3c, 0x0e, 0x3f, 0xf8, 0xff, 0xfc, 0x70, 0x3c, 0x7f, 0xf8, 
    0xe3, 0xe3, 0x8f, 0xff, 0x1f, 0xfc, 0x3c, 0x0e, 0x1f, 0xf8, 0xff, 0xf8, 0x70, 0x3c, 0x7f, 0xf8, 
};

void UITask::begin(NodePrefs* node_prefs, const char* build_date, const char* firmware_version, MyMesh* mesh) {
  _prevBtnState = HIGH;
  _auto_off = millis() + BOOT_AUTO_OFF_MILLIS;
  _started_at = millis();
  _node_prefs = node_prefs;
  _mesh = mesh;
  _page = PAGE_NODE;
  _display->turnOn();

#if defined(PIN_USER_BTN) && defined(DISPLAY_CLASS)
  user_btn.begin();
#endif

  // The whole version (v1.18.0-pces_v1.1.3): the PCES part is what tells one release from another.
  snprintf(_version, sizeof(_version), "%s", firmware_version);
  snprintf(_build_date, sizeof(_build_date), "%s", build_date);
}

// The MeshCore logo, centered, with its top at y.
void UITask::renderLogo(int y) {
  _display->setColor(UIColor::corp_blue);
  int logoWidth = 128;
  _display->drawXbm((_display->width() - logoWidth) / 2, y, meshcore_logo, logoWidth, 13);
  _display->setColor(UIColor::primary_txt);
  _display->setTextSize(1);
}

// A page's title, with its number (as "2/5") on the right and a rule underneath.
void UITask::renderTitle(const char* title) {
  char number[8];
  snprintf(number, sizeof(number), "%d/%d", _page + 1, PAGE_COUNT);
  _display->setColor(UIColor::primary_txt);
  _display->setTextSize(1);
  _display->setCursor(0, 0);
  _display->print(title);
  _display->drawTextRightAlign(_display->width() - 1, 0, number);
  _display->fillRect(0, TITLE_HEIGHT - 2, _display->width(), 1);
}

// One line of a page under the title (line 0 is the first), cut to the display's width.
void UITask::renderLine(int line, const char* text) {
  char cut[LINE_CHARS + 1];
  snprintf(cut, sizeof(cut), "%s", text);
  _display->setCursor(0, TITLE_HEIGHT + 1 + line * LINE_HEIGHT);
  _display->print(cut);
}

// "45s", "12m", "3h", "2d": how long ago, in its largest whole unit.
static void formatAgo(char* out, size_t len, uint32_t secs) {
  if (secs < 60) {
    snprintf(out, len, "%lus", (unsigned long)secs);
  } else if (secs < 3600) {
    snprintf(out, len, "%lum", (unsigned long)(secs / 60));
  } else if (secs < 86400) {
    snprintf(out, len, "%luh", (unsigned long)(secs / 3600));
  } else {
    snprintf(out, len, "%lud", (unsigned long)(secs / 86400));
  }
}

// "3d 04:12" or "04:12:30": an uptime.
static void formatUptime(char* out, size_t len, uint32_t secs) {
  unsigned long days = secs / 86400;
  unsigned long hours = (secs / 3600) % 24;
  unsigned long minutes = (secs / 60) % 60;
  if (days > 0) {
    snprintf(out, len, "%lud %02lu:%02lu", days, hours, minutes);
  } else {
    snprintf(out, len, "%02lu:%02lu:%02lu", hours, minutes, (unsigned long)(secs % 60));
  }
}

// A share of the uptime as a percentage with one decimal, "0.4".
static void formatShare(char* out, size_t len, uint32_t part, uint32_t whole) {
  if (whole == 0) {
    snprintf(out, len, "0.0");
    return;
  }
  unsigned long tenths = (unsigned long)(((uint64_t)part * 1000 + whole / 2) / whole);
  snprintf(out, len, "%lu.%lu", tenths / 10, tenths % 10);
}

// A signed value kept as x 4 (SNR), as "+11.5" or "-3.25" cut to one decimal.
static void formatQuarter(char* out, size_t len, int value_x4) {
  const char* sign = "+";
  if (value_x4 < 0) {
    sign = "-";
    value_x4 = -value_x4;
  }
  int whole = value_x4 / 4;
  int tenths = (value_x4 % 4) * 25 / 10;
  snprintf(out, len, "%s%d.%d", sign, whole, tenths);
}

void UITask::renderNodePage() {
  char tmp[40];
  renderTitle("Node");
  renderLine(0, _node_prefs->node_name);
  renderLine(1, _version);
  snprintf(tmp, sizeof(tmp), "%.3f MHz SF%d", _node_prefs->freq, _node_prefs->sf);
  renderLine(2, tmp);
  snprintf(tmp, sizeof(tmp), "BW %.1f CR%d %ddBm", _node_prefs->bw, _node_prefs->cr, (int)_node_prefs->tx_power_dbm);
  renderLine(3, tmp);

  RepeaterStats stats;
  _mesh->getStats(stats);
  char uptime[16];
  formatUptime(uptime, sizeof(uptime), stats.total_up_time_secs);
  if (stats.batt_milli_volts > 0) {
    snprintf(tmp, sizeof(tmp), "Up %s %u.%02uV", uptime, stats.batt_milli_volts / 1000,
             (stats.batt_milli_volts % 1000) / 10);
  } else {
    snprintf(tmp, sizeof(tmp), "Up %s", uptime);
  }
  renderLine(4, tmp);
}

void UITask::renderRadioPage() {
  char tmp[40];
  char snr[8];
  char tx_share[8];
  char rx_share[8];
  RepeaterStats stats;
  _mesh->getStats(stats);
  renderTitle("Radio");
  snprintf(tmp, sizeof(tmp), "Noise %d dBm", (int)stats.noise_floor);
  renderLine(0, tmp);
  formatQuarter(snr, sizeof(snr), stats.last_snr);
  snprintf(tmp, sizeof(tmp), "Last %ddBm %sdB", (int)stats.last_rssi, snr);
  renderLine(1, tmp);
  formatShare(tx_share, sizeof(tx_share), stats.total_air_time_secs, stats.total_up_time_secs);
  formatShare(rx_share, sizeof(rx_share), stats.total_rx_air_time_secs, stats.total_up_time_secs);
  snprintf(tmp, sizeof(tmp), "Air TX %s%% RX %s%%", tx_share, rx_share);
  renderLine(2, tmp);
  snprintf(tmp, sizeof(tmp), "Queue %u", (unsigned)stats.curr_tx_queue_len);
  renderLine(3, tmp);
  snprintf(tmp, sizeof(tmp), "RX errors %lu", (unsigned long)stats.n_recv_errors);
  renderLine(4, tmp);
}

void UITask::renderPacketsPage() {
  char tmp[40];
  RepeaterStats stats;
  _mesh->getStats(stats);
  renderTitle("Packets");
  snprintf(tmp, sizeof(tmp), "Recv %lu", (unsigned long)stats.n_packets_recv);
  renderLine(0, tmp);
  snprintf(tmp, sizeof(tmp), " flood %lu dir %lu", (unsigned long)stats.n_recv_flood, (unsigned long)stats.n_recv_direct);
  renderLine(1, tmp);
  snprintf(tmp, sizeof(tmp), "Sent %lu", (unsigned long)stats.n_packets_sent);
  renderLine(2, tmp);
  snprintf(tmp, sizeof(tmp), " flood %lu dir %lu", (unsigned long)stats.n_sent_flood, (unsigned long)stats.n_sent_direct);
  renderLine(3, tmp);
  snprintf(tmp, sizeof(tmp), "Dups flood %u dir %u", (unsigned)stats.n_flood_dups, (unsigned)stats.n_direct_dups);
  renderLine(4, tmp);
}

void UITask::renderNeighboursPage() {
  char tmp[40];
  snprintf(tmp, sizeof(tmp), "Neighbours %d", _mesh->getNeighbourCount());
  renderTitle(tmp);
  const NeighbourInfo* recent[NEIGHBOUR_LINES];
  int count = _mesh->getRecentNeighbours(recent, NEIGHBOUR_LINES);
  if (count == 0) {
    renderLine(0, "none heard yet");
    return;
  }
  uint32_t now = _mesh->getRTCClock()->getCurrentTime();
  for (int i = 0; i < count; i++) {
    char hex[9];
    char snr[8];
    char ago[8];
    mesh::Utils::toHex(hex, recent[i]->id.pub_key, 4);
    formatQuarter(snr, sizeof(snr), recent[i]->snr);
    uint32_t secs = 0;
    if (now > recent[i]->heard_timestamp) {
      secs = now - recent[i]->heard_timestamp;
    }
    formatAgo(ago, sizeof(ago), secs);
    snprintf(tmp, sizeof(tmp), "%s %5s %4s", hex, snr, ago);
    renderLine(i, tmp);
  }
}

void UITask::renderPcesPage() {
  char tmp[40];
  renderTitle("PCES");
#if defined(PCES_OTA)
  char state[24];
  char boot[24];
  _mesh->formatOtaDisplay(state, boot, sizeof(state));
  snprintf(tmp, sizeof(tmp), "Update: %s", state);
  renderLine(0, tmp);
  snprintf(tmp, sizeof(tmp), "Boot: %s", boot);
  renderLine(1, tmp);
#else
  renderLine(0, "Update: not in build");
#endif
  snprintf(tmp, sizeof(tmp), "Link stats: %s", _mesh->isLinkStatsOn() ? "on" : "off");
  renderLine(2, tmp);
  snprintf(tmp, sizeof(tmp), "Load: %s", _mesh->isLoadOn() ? "on" : "off");
  renderLine(3, tmp);
  DateTime now(_mesh->getRTCClock()->getCurrentTime());
  snprintf(tmp, sizeof(tmp), "%02d:%02d %d/%d/%d UTC", now.hour(), now.minute(), now.day(), now.month(), now.year());
  renderLine(4, tmp);
}

void UITask::renderCurrScreen() {
  if (millis() < _started_at + BOOT_SCREEN_MILLIS) { // boot screen: MeshCore, powered by PCES
    renderLogo(3);
    _display->drawTextCentered(_display->width() / 2, 20, TAGLINE);
    _display->drawTextCentered(_display->width() / 2, 32, _version);
    _display->drawTextCentered(_display->width() / 2, 43, _build_date);
    _display->drawTextCentered(_display->width() / 2, 54, "< Repeater >");
  } else if (_powering_off_at > 0) {
    renderLogo(3);
    _display->drawTextCentered(_display->width() / 2, 22, TAGLINE);
    _display->drawTextCentered(_display->width() / 2, 48, "Turning OFF");
  } else if (_page == PAGE_RADIO) {
    renderRadioPage();
  } else if (_page == PAGE_PACKETS) {
    renderPacketsPage();
  } else if (_page == PAGE_NEIGHBOURS) {
    renderNeighboursPage();
  } else if (_page == PAGE_PCES) {
    renderPcesPage();
  } else {
    renderNodePage();
  }
}

void UITask::loop() {
#if defined(PIN_USER_BTN) && defined(DISPLAY_CLASS)
  int ev = user_btn.check();
  if (ev == BUTTON_EVENT_CLICK) {
    if (_display->isOn()) {
      // A click while the display is on shows the next page; while it is off, it only wakes it.
      _page = (_page + 1) % PAGE_COUNT;
      _next_refresh = 0;
    } else {
      _display->turnOn();
    }
    _auto_off = millis() + AUTO_OFF_MILLIS;   // extend auto-off timer
  } else if (ev == BUTTON_EVENT_LONG_PRESS) {
      _display->turnOn();
      Serial.println("Powering Off");
      _powering_off_at = millis() + POWEROFF_DELAY; 
  }
#endif

  if (_display->isOn()) {
    if (millis() >= _next_refresh) {
      _display->startFrame();
      renderCurrScreen();
      _display->endFrame();

      _next_refresh = millis() + 1000;   // refresh every second
    }
    if (millis() > _auto_off) {
      _display->turnOff();
    }
  }

  if (_powering_off_at > 0) { // power off timer armed
#if defined(LED_PIN) && defined(LED_STATE_ON)
    digitalWrite(LED_PIN, LED_STATE_ON); // switch on the led until poweroff
    delay(1000);
    digitalWrite(LED_PIN, !LED_STATE_ON); // off LED
#endif
    if (millis() > _powering_off_at) {
      _board->powerOff();  // should not return
    }
  }
}
