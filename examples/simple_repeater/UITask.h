#pragma once

#include <helpers/ui/DisplayDriver.h>
#include <helpers/CommonCLI.h>

class MyMesh;

// The repeater's display: a boot screen, then pages of status that the user button steps through.
class UITask {
  mesh::MainBoard* _board;
  DisplayDriver* _display;
  MyMesh* _mesh;
  unsigned long _next_read, _next_refresh, _auto_off;
  int _prevBtnState;
  NodePrefs* _node_prefs;
  char _version[32];
  char _build_date[16];
  unsigned long _powering_off_at = 0;
  unsigned long _started_at = 0;
  int _page = 0;

  void renderCurrScreen();
  void renderLogo(int y);
  void renderTitle(const char* title);
  void renderLine(int line, const char* text);
  void renderNodePage();
  void renderRadioPage();
  void renderPacketsPage();
  void renderNeighboursPage();
  void renderPcesPage();
public:
  UITask(mesh::MainBoard& board, DisplayDriver& display) : _board(&board), _display(&display), _mesh(NULL) { _next_read = _next_refresh = 0; }
  void begin(NodePrefs* node_prefs, const char* build_date, const char* firmware_version, MyMesh* mesh);

  void loop();
};
