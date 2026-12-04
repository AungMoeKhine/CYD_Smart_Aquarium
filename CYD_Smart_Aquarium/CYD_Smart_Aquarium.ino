#include <Arduino.h>
#include <esp_heap_caps.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <Preferences.h>
#include <time.h>
#include <AMK_CYD_Universal_TFT.h>
#include <AMK_Responsive_UI.h>

#include "gfx_engine.h"
#include "tank_sim.h"

/* --- Display & Touch (AMK_CYD_Universal_TFT) --- */
AMK_CYD_display display;
AMK_CYD_touch   touch;
TFT_eSPI        tft;

/* --- Hardware Pins (LDR & BOOT) --- */
#define LDR_PIN           34
#define BOOT_BTN_PIN      0
#define NUM_LDR_READINGS  10
#define NIGHT_START_HOUR  21
#define NIGHT_END_HOUR    6

/* --- Double-Buffered Strip Buffers + Dual-Core Pipeline --- */
static uint32_t *s_strip32     = nullptr;
static uint16_t *s_strip565[2] = { nullptr, nullptr };

static SemaphoreHandle_t s_semStart = nullptr;
static SemaphoreHandle_t s_semReady = nullptr;
static volatile int      s_renderY0  = 0;
static volatile int      s_renderH   = 0;
static volatile int      s_renderBuf = 0;

static void IRAM_ATTR stripRenderTask(void *arg)
{
  (void)arg;
  for (;;) {
    xSemaphoreTake(s_semStart, portMAX_DELAY);
    canvas_t cv = { s_strip32, s_renderY0, s_renderH };
    tank_strip(&cv);
    gfx_pack565(&cv, s_strip565[s_renderBuf], 1);
    xSemaphoreGive(s_semReady);
  }
}

/* --- Preferences (NVS) --- */
Preferences prefs;
static bool    autoBrightness   = true;   // Always default true per CYD standard
static int     manualBrightness = 200;
static int     activeBrightness = 200;
static String  systemTzString   = "MMT-6:30"; // Default Myanmar Time (UTC+6:30)

/* --- LDR Moving Average & Hysteresis --- */
static int   ldrReadings[NUM_LDR_READINGS];
static int   ldrIndex = 0;
static long  ldrTotal = 0;
static int   ldrAvg   = 2000;
static bool  isRoomDark = false;
static unsigned long lastDarkFlipMs = 0;

/* --- NTP Time State --- */
static bool isTimeSynced = false;

static void displayBootMessage(const String& msg)
{
  AMK_FontProfile ui = AMK_getFontProfile(tft.width(), tft.height());
  int maxW = tft.width() - ui.marginOuter * 6;

  tft.fillScreen(0x0410);
  tft.drawRoundRect(ui.marginOuter * 2, tft.height() / 4,
                    tft.width() - ui.marginOuter * 4, tft.height() / 2,
                    ui.cardRadius, 0x07FF);

  tft.setFreeFont(ui.bodyFont);
  tft.setTextSize(1);
  tft.setTextColor(0xFFFF, 0x0410);
  tft.setTextDatum(MC_DATUM);

  /* Auto-wrap by words using tft.textWidth() so text never overflows left/right */
  String lines[6];
  int nLines = 0;
  int start = 0;
  while (start < (int)msg.length() && nLines < 6) {
    int nl = msg.indexOf('\n', start);
    String para = (nl >= 0) ? msg.substring(start, nl) : msg.substring(start);
    start = (nl >= 0) ? (nl + 1) : msg.length();

    String cur = "";
    int p = 0;
    while (p < (int)para.length() && nLines < 6) {
      int sp = para.indexOf(' ', p);
      String word = (sp >= 0) ? para.substring(p, sp) : para.substring(p);
      p = (sp >= 0) ? (sp + 1) : para.length();
      String cand = cur.length() ? (cur + " " + word) : word;
      if (tft.textWidth(cand) <= maxW) {
        cur = cand;
      } else {
        if (cur.length()) lines[nLines++] = cur;
        cur = word;
      }
    }
    if (cur.length() && nLines < 6) lines[nLines++] = cur;
  }

  int lineH = tft.fontHeight() + 4;
  int totalH = nLines * lineH;
  int y0 = (tft.height() - totalH) / 2 + lineH / 2;
  for (int i = 0; i < nLines; i++) {
    tft.drawString(lines[i], tft.width() / 2, y0 + i * lineH);
  }
  tft.setFreeFont(nullptr);
}

void adjustBrightness()
{
  static unsigned long lastReadTime = 0;
  static int lastAppliedBrightness = -1;
  unsigned long now = millis();

  /* Throttle ADC smoothing to ~80ms (bypassed during initial 10ms boot priming) */
  if (lastAppliedBrightness >= 0 && (now - lastReadTime < 80)) return;
  lastReadTime = now;

  ldrTotal -= ldrReadings[ldrIndex];
  ldrReadings[ldrIndex] = analogRead(LDR_PIN);
  ldrTotal += ldrReadings[ldrIndex];
  ldrIndex = (ldrIndex + 1) % NUM_LDR_READINGS;
  ldrAvg = (int)(ldrTotal / NUM_LDR_READINGS);

  uint8_t blPin = display.backlightPin();
  if (autoBrightness) {
    /* CYD LDR is inverted: bright light = low ADC (0..200 -> 255), dark = high ADC (1024+ -> 20) */
    int target = constrain(map(ldrAvg, 0, 1024, 255, 20), 20, 255);
    if (abs(target - lastAppliedBrightness) >= 4 || lastAppliedBrightness < 0) {
      lastAppliedBrightness = target;
      activeBrightness = target;
      analogWrite(blPin, activeBrightness);
    }
  } else {
    if (manualBrightness != lastAppliedBrightness) {
      lastAppliedBrightness = manualBrightness;
      activeBrightness = manualBrightness;
      analogWrite(blPin, activeBrightness);
    }
  }

  /* Inverted LDR hysteresis for room dark detection: high ADC = dark, low ADC = bright */
  if (!isRoomDark && ldrAvg > 750) {
    if (now - lastDarkFlipMs > 4000) {
      isRoomDark = true;
      lastDarkFlipMs = now;
    }
  } else if (isRoomDark && ldrAvg < 550) {
    if (now - lastDarkFlipMs > 4000) {
      isRoomDark = false;
      lastDarkFlipMs = now;
    }
  }
}

static bool ensureTimeSynced()
{
  isTimeSynced = false;
  struct tm timeinfo = {};
  delay(400); /* Let DHCP/DNS settle after WiFi connect */

  static const char *NTP_S1[3] = { "pool.ntp.org", "time.google.com", "time.cloudflare.com" };
  static const char *NTP_S2[3] = { "time.google.com", "time.cloudflare.com", "pool.ntp.org" };
  static const char *NTP_S3[3] = { "time.cloudflare.com", "pool.ntp.org", "time.google.com" };

  for (int attempt = 1; attempt <= 3; attempt++) {
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.reconnect();
      for (int w = 0; w < 25 && WiFi.status() != WL_CONNECTED; w++) delay(120);
    }
    displayBootMessage("Syncing NTP Time...\nAttempt " + String(attempt) + "/3");
    configTzTime(systemTzString.c_str(), NTP_S1[attempt - 1], NTP_S2[attempt - 1], NTP_S3[attempt - 1]);

    /* Wait up to ~10 seconds per attempt for DNS + NTP response */
    for (int i = 0; i < 65; i++) {
      if (getLocalTime(&timeinfo, 50)) {
        if (timeinfo.tm_year > (2023 - 1900)) {
          isTimeSynced = true;
          displayBootMessage("Time Synced!");
          delay(250);
          return true;
        }
      }
      delay(100);
    }
  }
  return false;
}

static void runWifiAndNtp(bool forcePortal)
{
  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  wm.setConnectTimeout(15);
  wm.setConfigPortalTimeout(120);

  WiFiManagerParameter p_tz("tz", "POSIX Timezone (e.g. MMT-6:30)", systemTzString.c_str(), 40);
  wm.addParameter(&p_tz);

  wm.setAPCallback([](WiFiManager* myWiFiManager) {
    displayBootMessage("WiFi Setup AP:\n" + myWiFiManager->getConfigPortalSSID() + "\nIP: " + WiFi.softAPIP().toString());
  });

  bool connected = false;
  if (forcePortal) {
    displayBootMessage("Opening WiFi Portal...");
    connected = wm.startConfigPortal("CYD_Aquarium_Setup");
  } else {
    displayBootMessage("Connecting WiFi...");
    connected = wm.autoConnect("CYD_Aquarium_Setup");
  }

  if (connected) {
    String newTz = String(p_tz.getValue());
    newTz.trim();
    if (newTz.length() > 0 && newTz != systemTzString) {
      systemTzString = newTz;
      prefs.begin("aquarium", false);
      prefs.putString("tz", systemTzString);
      prefs.end();
    }
    ensureTimeSynced();
  }

  /* Turn off WiFi after NTP sync to maximize free RAM and smooth FPS */
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

static void loadSettings(tank_settings_t *ts)
{
  prefs.begin("aquarium", true);
  autoBrightness   = prefs.getBool("auto_bl", true);
  manualBrightness = prefs.getInt("man_bl", 200);
  systemTzString   = prefs.getString("tz", "MMT-6:30");
  size_t len = prefs.getBytes("tank_cfg", ts, sizeof(tank_settings_t));
  prefs.end();

  if (len != sizeof(tank_settings_t)) {
    memset(ts, 0, sizeof(tank_settings_t));
    ts->stock[SP_FANTAIL]   = 1;
    ts->stock[SP_ANGELFISH] = 1;
    ts->stock[SP_NEON]      = 3;
    ts->stock[SP_CLOWN]     = 1;
    ts->stock[SP_CORY]      = 1;
    ts->stock[SP_BARB]      = 1;
    ts->stock[SP_YUANBAO]   = 1;
    ts->stock[SP_SHRIMP]    = 2;
    ts->stock[SP_OTO]       = 2;
    ts->stock[SP_AROWANA]   = 1;
    ts->heater_on           = 1;
    ts->air_pump_on         = 1;
    ts->light_mode          = LIGHT_AUTO;
    ts->active_day_light    = LIGHT_DAYLIGHT;
    ts->pace_mode           = PACE_1X;
    prefs.begin("aquarium", false);
    prefs.putBytes("tank_cfg", ts, sizeof(tank_settings_t));
    prefs.end();
  }
}

static void saveTankSettings()
{
  tank_settings_t ts;
  tank_get_settings(&ts);
  prefs.begin("aquarium", false);
  prefs.putBytes("tank_cfg", &ts, sizeof(tank_settings_t));
  prefs.end();
}

static bool loadEcology(tank_ecology_t *eco)
{
  prefs.begin("aquarium", true);
  size_t len = prefs.getBytes("eco_cfg", eco, sizeof(tank_ecology_t));
  prefs.end();
  return (len == sizeof(tank_ecology_t));
}

static void saveEcology()
{
  tank_ecology_t eco;
  tank_get_ecology(&eco);
  prefs.begin("aquarium", false);
  prefs.putBytes("eco_cfg", &eco, sizeof(tank_ecology_t));
  prefs.end();
}

void setup()
{
  Serial.begin(115200);
  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);

  /* 1. Initialize display first so AMK_CYD_Universal_TFT probes hardware & backlight pin */
  tft.init();
  tft.setRotation(3); // Match Mini_Weather_Station default landscape orientation
  tft.setSwapBytes(true);
  tft.fillScreen(0x0000);

  g_gfx_w = tft.width();
  g_gfx_h = tft.height();
  if (g_gfx_w > GFX_MAX_W) g_gfx_w = GFX_MAX_W;

  s_strip32     = (uint32_t *)malloc((size_t)g_gfx_w * GFX_STRIP_H * sizeof(uint32_t));
  s_strip565[0] = (uint16_t *)heap_caps_malloc((size_t)g_gfx_w * GFX_STRIP_H * sizeof(uint16_t), MALLOC_CAP_DMA);
  s_strip565[1] = (uint16_t *)heap_caps_malloc((size_t)g_gfx_w * GFX_STRIP_H * sizeof(uint16_t), MALLOC_CAP_DMA);
  if (!s_strip565[0]) s_strip565[0] = (uint16_t *)malloc((size_t)g_gfx_w * GFX_STRIP_H * sizeof(uint16_t));
  if (!s_strip565[1]) s_strip565[1] = (uint16_t *)malloc((size_t)g_gfx_w * GFX_STRIP_H * sizeof(uint16_t));
  if (!s_strip32 || !s_strip565[0] || !s_strip565[1]) {
    Serial.println("ERR: Strip buffer alloc failed!");
    while (1) delay(1000);
  }

  /* Auto-check 80 MHz SPI capability once and cache result in NVS */
  cydr_speed_test_t spdRec = {};
  if (!cydr_loadSpeedTest(spdRec) || spdRec.result == CYDR_SPEED_UNTESTED) {
    displayBootMessage("Testing 80MHz SPI...");
    int wins = 0;
    int bad = display.stressTest(80000000, 1500, nullptr, &wins);
    spdRec.result = (bad == 0 && wins > 0) ? CYDR_SPEED_PASSED : CYDR_SPEED_FAILED;
    spdRec.hz = 80000000;
    spdRec.windows = (int32_t)wins;
    spdRec.bad = bad;
    cydr_saveSpeedTest(spdRec);
  }
  if (spdRec.result == CYDR_SPEED_PASSED) {
    display.changeSpiClock(80000000);
  }
  Serial.printf("SPI Clock: %u MHz\n", (unsigned)(display.spiClock() / 1000000));

  s_semStart = xSemaphoreCreateBinary();
  s_semReady = xSemaphoreCreateBinary();
  xTaskCreatePinnedToCore(stripRenderTask, "strip_render", 4096, nullptr, 2, nullptr, 0);

  /* 2. Configure backlight PWM on auto-detected pin */
  pinMode(LDR_PIN, INPUT);
  uint8_t blPin = display.backlightPin();
  pinMode(blPin, OUTPUT);
  analogWriteResolution(blPin, 8);
  analogWrite(blPin, activeBrightness);

  /* 3. Load NVS settings & prime LDR filter (10 quick cycles) */
  tank_settings_t ts;
  loadSettings(&ts);
  for (int i = 0; i < NUM_LDR_READINGS; i++) {
    adjustBrightness();
    delay(10);
  }

  /* 4. Sync NTP time once at boot (hold BOOT at power-on to force WiFi portal) */
  bool forcePortal = (digitalRead(BOOT_BTN_PIN) == LOW);
  runWifiAndNtp(forcePortal);

  /* 5. Initialize aquarium simulation & restore ecology state from NVS */
  tank_init(&ts);
  tank_ecology_t eco;
  if (loadEcology(&eco)) {
    tank_set_ecology(&eco);
  }
}

void loop()
{
  /* Mandatory first line: responsive LDR auto-dimming */
  adjustBrightness();

  /* Check BOOT button long-press (3s) to re-open WiFi/TZ setup portal */
  static unsigned long bootDownMs = 0;
  if (digitalRead(BOOT_BTN_PIN) == LOW) {
    if (bootDownMs == 0) bootDownMs = millis();
    else if (millis() - bootDownMs > 3000) {
      bootDownMs = 0;
      runWifiAndNtp(true);
    }
  } else {
    bootDownMs = 0;
  }

  /* Update NTP hour/minute & day/night signal (cached so it never glitches back to 12:00) */
  static int lastHour24 = 12, lastMinute = 0, lastIsNtpNight = 0;
  static unsigned long lastTimePollMs = 0;
  unsigned long nowTimeMs = millis();
  if (isTimeSynced && (lastTimePollMs == 0 || nowTimeMs - lastTimePollMs >= 1000)) {
    lastTimePollMs = nowTimeMs;
    struct tm ti = {};
    if (getLocalTime(&ti, 0) && ti.tm_year > (2023 - 1900)) {
      lastHour24 = ti.tm_hour;
      lastMinute = ti.tm_min;
      lastIsNtpNight = (lastHour24 >= NIGHT_START_HOUR || lastHour24 < NIGHT_END_HOUR) ? 1 : 0;
    }
  }
  tank_set_env(isTimeSynced ? 1 : 0, lastHour24, lastMinute, lastIsNtpNight, isRoomDark ? 1 : 0);

  /* Read touch input */
  uint16_t tx = 0, ty = 0;
  bool pressed = tft.getTouch(&tx, &ty);
  tank_touch((int)tx, (int)ty, pressed ? 1 : 0);

  if (tank_settings_dirty()) {
    saveTankSettings();
  }

  /* NVS-friendly debounced ecology save (at most once per 60s, and 8s after last touch) */
  static bool ecoPending = false;
  static unsigned long lastTouchMs = 0;
  static unsigned long lastEcoSaveMs = 0;
  if (pressed) lastTouchMs = millis();
  if (tank_ecology_dirty()) ecoPending = true;
  unsigned long nowEco = millis();
  if (ecoPending && (nowEco - lastTouchMs >= 8000) && (nowEco - lastEcoSaveMs >= 60000)) {
    saveEcology();
    ecoPending = false;
    lastEcoSaveMs = nowEco;
  }

  /* Step simulation & pipeline dual-core strip rendering with SPI DMA */
  tank_frame(millis());
  int renderLimitY = tank_dock_dirty() ? g_gfx_h : tank_dock_y();

  int buf = 0;
  int firstH = (GFX_STRIP_H <= g_gfx_h) ? GFX_STRIP_H : g_gfx_h;
  s_renderY0 = 0; s_renderH = firstH; s_renderBuf = buf;
  xSemaphoreGive(s_semStart);

  for (int y0 = 0; y0 < renderLimitY; y0 += GFX_STRIP_H) {
    int h = (y0 + GFX_STRIP_H <= g_gfx_h) ? GFX_STRIP_H : (g_gfx_h - y0);
    xSemaphoreTake(s_semReady, portMAX_DELAY);

    int nextY0 = y0 + GFX_STRIP_H;
    int nextBuf = 1 - buf;
    if (nextY0 < renderLimitY) {
      int nextH = (nextY0 + GFX_STRIP_H <= g_gfx_h) ? GFX_STRIP_H : (g_gfx_h - nextY0);
      s_renderY0 = nextY0; s_renderH = nextH; s_renderBuf = nextBuf;
      xSemaphoreGive(s_semStart);
    }

    /* Core 1 queues async SPI DMA strip while Core 0 renders next strip in parallel! */
    display.flushRegion(0, y0, g_gfx_w - 1, y0 + h - 1, s_strip565[buf], false);
    buf = nextBuf;
  }
  display.waitFlush(); /* Ensure last DMA strip completes before next SPI touch read */

  /* Log measured FPS every 5 seconds */
  static uint32_t fpsFrames = 0, fpsLastMs = 0;
  fpsFrames++;
  uint32_t nowFps = millis();
  if (nowFps - fpsLastMs >= 5000) {
    if (fpsLastMs > 0) {
      float fps = (float)fpsFrames * 1000.0f / (float)(nowFps - fpsLastMs);
      Serial.printf("[Aquarium] %.1f FPS | Free Heap: %u\n", fps, (unsigned)ESP.getFreeHeap());
    }
    fpsFrames = 0;
    fpsLastMs = nowFps;
  }
}
