#include "ams_bridge.h"

#include <SPI.h>
#include <TFT_eSPI.h>
#include <Arduino.h>
#include <time.h>
#include <WiFi.h>

#include "esp32-hal-alloc-ble-mem.h"
#include "ble_ams.h"
#include "secrets.h"
#include "ams_client.h"
#include "main_ui.h"

TFT_eSPI tft = TFT_eSPI();

// Touch calibration. Run TFT_eSPI's "Touch_calibrate" example (examples >
// 480 x 320 > Touch_calibrate), then paste the 5 numbers it prints here.
uint16_t calData[5] = { 301, 3538, 296, 3494, 6 };

// ---------- Layout ----------
const int SCREEN_W = 480;
const int MARGIN   = 16;

// Now Playing page
const int COVER_X = 16, COVER_Y = 46, COVER_SIZE = 140;
const int TEXT_X = 174;
const int TEXT_W = SCREEN_W - MARGIN - TEXT_X;
const int LABEL_Y = 70;
const int TITLE_Y = 94;
const int ARTIST_Y = 128;
const int ALBUM_Y = 152;
const int BAR_X = 16, BAR_Y = 196, BAR_W = 448, BAR_H = 5;
const int TIME_Y = 208;
const int BTN_CY = 280;
const int X_SHUFFLE = 155, X_PREV = 224, X_PLAY = 298, X_NEXT = 373, X_REPEAT = 442;

// Clock page
const int CLOCK_Y = 60, CLOCK_H = 140;     // area cleared when the time changes
const int CLOCK_TIME_Y = 68;               // top of the big digits (font 8 is 75 px tall)
const int CLOCK_DATE_Y = 160;
const int MINI_X = 16, MINI_Y = 244, MINI_W = 448, MINI_H = 64;
const int MINI_TEXT_X = 84, MINI_TEXT_W = 300;
const int MINI_BTN_X = 432, MINI_BTN_Y = 276, MINI_BTN_R = 24;

// Touch zones (x/y in screen pixels)
const int TOP_BAR_H = 50;
const int ZONE_CLOCK_X1 = 170, ZONE_CLOCK_X2 = 310;   // tap here on Now Playing
const int ZONE_BACK_X2 = 150;                          // tap x < this on Clock page

// ---------- Colours (RGB565, from the mockup) ----------
uint16_t C_BG, C_PANEL, C_TEXT, C_SUB, C_DIM, C_ACCENT, C_TRACK, C_BORDER;

// ---------- State ----------
const int PAGE_NOW_PLAYING = 0, PAGE_CLOCK = 1;
int  curPage = PAGE_NOW_PLAYING;

String curTitle = "", curArtist = "", curAlbum = "";
int  curDuration = 0;   // seconds
int  curElapsed  = 0;   // seconds
static uint32_t lastAmsPlaybackMs = 0;
bool curPlaying  = true;
static bool phoneConnected = false;

const char *DAYS[]   = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char *MONTHS[] = {"January", "February", "March", "April", "May", "June", "July",
                        "August", "September", "October", "November", "December"};

// ---------- Helpers ----------
String fitText(const String &s, int maxW, int font) {
  if (tft.textWidth(s, font) <= maxW) return s;
  String t = s;
  while (t.length() > 1 && tft.textWidth(t + "...", font) > maxW) {
    t.remove(t.length() - 1);
  }
  return t + "...";
}

String fmtTime(int sec) {
  char buf[16];
  snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
  return String(buf);
}

static const char* deviceLabel() {
  return phoneConnected ? "iPhone" : "Waiting for iPhone...";
}

// Draws one line of text and clears whatever was there before.
// bg = -1 means "use the screen background".
void drawLine(const String &s, int x, int y, int font, uint16_t fg, int padW,
              uint8_t datum = TL_DATUM, int bg = -1) {
  uint16_t b = (bg < 0) ? C_BG : (uint16_t)bg;
  tft.setTextDatum(datum);
  tft.setTextColor(fg, b);
  tft.setTextPadding(padW);
  tft.drawString(fitText(s, padW, font), x, y, font);
  tft.setTextPadding(0);
}

// ---------- Wi-Fi and time ----------
// Prints every network the ESP32 can see. Names are in [brackets] so a
// trailing space is visible. Delete once Wi-Fi works.

void startClock() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) delay(250);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected");
  } else {
    // 1 = name not found, 4 = connect failed (often wrong password), 6 = disconnected
    Serial.printf("WiFi FAILED, status %d\n", WiFi.status());
  }
  configTzTime("EST5EDT,M3.2.0,M11.1.0", "pool.ntp.org", "time.nist.gov");
}

// hm = "19:41" or "7:41", suffix = "" or "AM"/"PM", date = "Monday, November 9".
// Returns false until the time has been synced.
bool getClockStrings(String &hm, String &suffix, String &date) {
  struct tm t;
  if (!getLocalTime(&t, 0)) return false;
  char buf[32];
  snprintf(buf, sizeof(buf), "%02d:%02d", t.tm_hour, t.tm_min);
  suffix = "";
  hm = buf;
  snprintf(buf, sizeof(buf), "%s, %s %d", DAYS[t.tm_wday], MONTHS[t.tm_mon], t.tm_mday);
  date = buf;
  return true;
}

void setElapsedFromAms(int sec) {
  lastAmsPlaybackMs = millis();
  setElapsed(sec);
}

// ---------- Shared icons ----------
// Round play/pause button, any size (r = radius).
void drawPlayPauseButton(int cx, int cy, int r) {
  int ih = r * 10 / 28;                         // icon half-height
  int bw = max(2, ih * 6 / 10);
  tft.fillCircle(cx, cy, r, C_ACCENT);
  if (curPlaying) {                             // pause bars
    tft.fillRect(cx - ih * 9 / 10, cy - ih, bw, ih * 2, C_BG);
    tft.fillRect(cx + ih * 3 / 10, cy - ih, bw, ih * 2, C_BG);
  } else {                                      // play triangle
    tft.fillTriangle(cx - ih * 7 / 10, cy - ih * 12 / 10,
                     cx - ih * 7 / 10, cy + ih * 12 / 10,
                     cx + ih * 13 / 10, cy, C_BG);
  }
}

// ===================== NOW PLAYING PAGE =====================
void drawCover() {
  tft.fillRoundRect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, 10, C_PANEL);
  int cx = COVER_X + COVER_SIZE / 2, cy = COVER_Y + COVER_SIZE / 2;
  tft.drawCircle(cx - 12, cy + 16, 8, C_SUB);
  tft.drawCircle(cx + 14, cy + 10, 8, C_SUB);
  tft.drawLine(cx - 4, cy + 16, cx - 4, cy - 22, C_SUB);
  tft.drawLine(cx + 22, cy + 10, cx + 22, cy - 28, C_SUB);
  tft.drawLine(cx - 4, cy - 22, cx + 22, cy - 28, C_SUB);
}

// Clock in the middle of the top bar. Redraws only when the text changes,
// or when force is true (after the screen has been cleared).
void drawTopBar(bool force = false) {
  static String lastText = "";
  String hm, suffix, date;
  String text = "--:--";
  if (getClockStrings(hm, suffix, date)) {
    text = suffix.length() ? hm + " " + suffix : hm;
  }
  if (force || text != lastText) {
    lastText = text;
    drawLine(text, SCREEN_W / 2, 14, 2, C_TEXT, 90, TC_DATUM);
  }
}

void drawLyricsButton() {
  tft.drawRoundRect(16, 258, 94, 44, 22, C_BORDER);
  for (int i = 0; i < 3; i++) {
    tft.drawFastHLine(30, 272 + i * 6, i == 1 ? 10 : 16, C_TEXT);
  }
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString("Lyrics", 54, BTN_CY, 2);
}

void drawShuffle() {
  int cx = X_SHUFFLE, cy = BTN_CY;
  tft.drawLine(cx - 9, cy + 7, cx + 9, cy - 7, C_SUB);
  tft.drawLine(cx - 9, cy - 7, cx + 9, cy + 7, C_SUB);
  tft.fillTriangle(cx + 6, cy - 9, cx + 6, cy - 3, cx + 11, cy - 6, C_SUB);
  tft.fillTriangle(cx + 6, cy + 9, cx + 6, cy + 3, cx + 11, cy + 6, C_SUB);
}

void drawRepeat() {
  int cx = X_REPEAT, cy = BTN_CY;
  tft.drawRoundRect(cx - 10, cy - 6, 20, 12, 5, C_SUB);
  tft.fillRect(cx - 2, cy - 8, 8, 4, C_BG);
  tft.fillTriangle(cx + 6, cy - 10, cx + 6, cy - 2, cx + 12, cy - 6, C_SUB);
}

void drawPrev() {
  int cx = X_PREV, cy = BTN_CY;
  tft.fillRect(cx - 10, cy - 10, 3, 20, C_TEXT);
  tft.fillTriangle(cx + 10, cy - 10, cx + 10, cy + 10, cx - 6, cy, C_TEXT);
}

void drawNext() {
  int cx = X_NEXT, cy = BTN_CY;
  tft.fillRect(cx + 7, cy - 10, 3, 20, C_TEXT);
  tft.fillTriangle(cx - 10, cy - 10, cx - 10, cy + 10, cx + 6, cy, C_TEXT);
}

void drawStateLabel() {
  drawLine(curPlaying ? "NOW PLAYING" : "PAUSED", TEXT_X, LABEL_Y, 2,
           curPlaying ? C_ACCENT : C_SUB, TEXT_W);
}

void drawTrackText() {
  drawLine(curTitle,  TEXT_X, TITLE_Y,  4, C_TEXT, TEXT_W);
  drawLine(curArtist, TEXT_X, ARTIST_Y, 2, C_TEXT, TEXT_W);
  drawLine(curAlbum,  TEXT_X, ALBUM_Y,  2, C_SUB,  TEXT_W);
}

void drawProgress() {
  tft.fillRoundRect(BAR_X, BAR_Y, BAR_W, BAR_H, 2, C_TRACK);
  if (curDuration > 0) {
    int w = (long)BAR_W * min(curElapsed, curDuration) / curDuration;
    if (w > 0) tft.fillRoundRect(BAR_X, BAR_Y, w, BAR_H, 2, C_ACCENT);
  }
  drawLine(fmtTime(curElapsed),  BAR_X,         TIME_Y, 2, C_SUB, 60, TL_DATUM);
  drawLine(fmtTime(curDuration), BAR_X + BAR_W, TIME_Y, 2, C_SUB, 60, TR_DATUM);
}

void drawScreen() {
  tft.fillScreen(C_BG);
  drawLine(deviceLabel(), MARGIN, 14, 2, C_SUB, 160, TL_DATUM);
  drawTopBar(true);
  drawCover();
  drawLyricsButton();
  drawShuffle();
  drawPrev();
  drawNext();
  drawRepeat();
  drawStateLabel();
  drawTrackText();
  drawPlayPauseButton(X_PLAY, BTN_CY, 28);
  drawProgress();
}

// ===================== CLOCK PAGE =====================
// Big time + date. Redraws only when the text changes (once a minute),
// or when force is true (right after the page is opened).
void drawClockBody(bool force) {
  static String lastKey = "";
  String hm, suffix, date;
  if (!getClockStrings(hm, suffix, date)) {
    hm = "--:--";
    suffix = "";
    date = "Waiting for time sync";
  }
  String key = hm + "|" + suffix + "|" + date;
  if (!force && key == lastKey) return;
  lastKey = key;

  tft.fillRect(0, CLOCK_Y, SCREEN_W, CLOCK_H, C_BG);

  // Font 8 = 75 px digits (needs LOAD_FONT8 in User_Setup.h)
  int wTime = tft.textWidth(hm, 8);
  int wSuf  = suffix.length() ? tft.textWidth(suffix, 4) + 10 : 0;
  int x0 = (SCREEN_W - (wTime + wSuf)) / 2;

  tft.setTextColor(C_TEXT, C_BG);
  tft.setTextDatum(TL_DATUM);
  tft.drawString(hm, x0, CLOCK_TIME_Y, 8);

  if (wSuf) {
    tft.setTextColor(C_ACCENT, C_BG);
    tft.setTextDatum(BL_DATUM);
    tft.drawString(suffix, x0 + wTime + 10, CLOCK_TIME_Y + 72, 4);
  }

  drawLine(date, SCREEN_W / 2, CLOCK_DATE_Y, 4, C_SUB, 440, TC_DATUM);
}

// Small player strip at the bottom of the clock page.
void drawMiniPlayerText() {
  drawLine(curTitle,  MINI_TEXT_X, 256, 2, C_TEXT, MINI_TEXT_W, TL_DATUM, C_PANEL);
  drawLine(curArtist, MINI_TEXT_X, 278, 2, C_SUB,  MINI_TEXT_W, TL_DATUM, C_PANEL);
}

void drawMiniPlayer() {
  tft.fillRoundRect(MINI_X, MINI_Y, MINI_W, MINI_H, 12, C_PANEL);
  tft.fillRoundRect(24, 252, 48, 48, 8, C_TRACK);          // cover placeholder
  tft.drawCircle(45, 285, 5, C_SUB);
  tft.drawLine(50, 285, 50, 267, C_SUB);
  tft.drawLine(50, 267, 58, 265, C_SUB);
  drawMiniPlayerText();
  drawPlayPauseButton(MINI_BTN_X, MINI_BTN_Y, MINI_BTN_R);
}

void drawClockPage() {
  tft.fillScreen(C_BG);
  // back link: chevron + label
  tft.drawLine(23, 17, 18, 22, C_TEXT);
  tft.drawLine(18, 22, 23, 27, C_TEXT);
  drawLine("Now Playing", 32, 14, 2, C_TEXT, 110);
  drawClockBody(true);
  drawMiniPlayer();
}

// ===================== PAGE SWITCHING + TOUCH =====================
void showPage(int page) {
  curPage = page;
  if (page == PAGE_NOW_PLAYING) drawScreen();
  else drawClockPage();
}

void setConnectionState(bool connected) {
  if (connected == phoneConnected) return;
  phoneConnected = connected;
  showPage(curPage);   // redraws, clearing the old label
}

static bool hit(int x, int y, int cx, int cy, int r = 30) {
  return abs(x - cx) <= r && abs(y - cy) <= r;
}

static void sendCmd(uint8_t cmd) {
  uint16_t conn = ams_conn_handle();
  if (conn != 0xFFFF) ble_send_remote_command(conn, cmd);   // 0xFFFF = not connected
}

void handleTouch() {
  static uint32_t lastTouch = 0;
  uint16_t x, y;
  if (!tft.getTouch(&x, &y, 300)) return;
  bool newTap = millis() - lastTouch > 250;
  lastTouch = millis();
  if (!newTap) return;                          // holding acts only once

  if (curPage == PAGE_NOW_PLAYING) {
    if (y < TOP_BAR_H && x > ZONE_CLOCK_X1 && x < ZONE_CLOCK_X2) showPage(PAGE_CLOCK);
    else if (hit(x, y, X_PLAY, BTN_CY))    sendCmd(RemoteCommandIDTogglePlayPause);
    else if (hit(x, y, X_PREV, BTN_CY))    sendCmd(RemoteCommandIDPreviousTrack);
    else if (hit(x, y, X_NEXT, BTN_CY))    sendCmd(RemoteCommandIDNextTrack);
    else if (hit(x, y, X_SHUFFLE, BTN_CY)) sendCmd(RemoteCommandIDAdvanceShuffleMode);
    else if (hit(x, y, X_REPEAT, BTN_CY))  sendCmd(RemoteCommandIDAdvanceRepeatMode);
  } else {
    if (y < TOP_BAR_H && x < ZONE_BACK_X2) showPage(PAGE_NOW_PLAYING);
    else if (hit(x, y, MINI_BTN_X, MINI_BTN_Y, MINI_BTN_R)) sendCmd(curPlaying ? RemoteCommandIDPause : RemoteCommandIDPlay);
  }
}

// ---------- Public API: call these when AMS data arrives ----------
// They only draw what is on the current page.
void setTrack(const String &title, const String &artist,
                    const String &album, int durationSec) {
  if (title != curTitle){
    curElapsed = 0;
  }
  curTitle = title;  curArtist = artist;  curAlbum = album;
  curDuration = durationSec;
  if (curPage == PAGE_NOW_PLAYING) {
    drawTrackText();
    drawProgress();
  } else {
    drawMiniPlayerText();
  }
}

void setPlaying(bool playing) {
  curPlaying = playing;
  if (curPage == PAGE_NOW_PLAYING) {
    drawStateLabel();
    drawPlayPauseButton(X_PLAY, BTN_CY, 28);
  } else {
    drawPlayPauseButton(MINI_BTN_X, MINI_BTN_Y, MINI_BTN_R);
  }
}

void setElapsed(int sec) {
  curElapsed = sec;
  if (curPage == PAGE_NOW_PLAYING) drawProgress();
}

// ---------- Arduino ----------
void setup() {
  Serial.begin(115200);

  tft.init();
  tft.setRotation(1);   // landscape, 480x320. Try 3 if the image is upside down.
  tft.setTouch(calData);

  C_BG     = tft.color565(11, 15, 20);
  C_PANEL  = tft.color565(24, 33, 42);
  C_TEXT   = tft.color565(242, 245, 247);
  C_SUB    = tft.color565(154, 167, 178);
  C_DIM    = tft.color565(95, 109, 121);
  C_ACCENT = tft.color565(61, 220, 151);
  C_TRACK  = tft.color565(36, 48, 57);
  C_BORDER = tft.color565(46, 59, 70);

  showPage(PAGE_NOW_PLAYING);   // show the layout first, Wi-Fi can take a few seconds

  startClock();
  ams_bridge_init();
  ams_client_init();
}

void loop() {
  ams_bridge_poll();
  handleTouch();

  static uint32_t lastTick = 0;
  if (millis() - lastTick >= 1000) {
    lastTick = millis();
    if (curPage == PAGE_NOW_PLAYING) drawTopBar();
    else drawClockBody(false);

    if (curPlaying && curDuration > 0 && curElapsed < curDuration && millis() - lastAmsPlaybackMs > 1500) {
      setElapsed(curElapsed + 1);
    }
  }
}