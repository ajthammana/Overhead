// Overhead: shows live data (nearby flights by default) on a 64x32 HUB75
// LED panel. The data source is a pluggable Provider (see registry.cpp); a
// background task fetches (feed.cpp) and this loop only draws.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESPmDNS.h>
#include <time.h>
#include "config.h"
#include "settings.h"
#include "display.h"
#include "logos.h"
#include "feed.h"
#include "web.h"

static FeedSnapshot view;     // what's on screen (static: a few KB)
static uint32_t viewVersion = 0;
static uint32_t bootScreenAt = 0;  // when the QR boot screen went up
static bool bootScreen = true;

// Paging and service-alert scrolling
static int pageIndex = 0;
static uint32_t pageShownAt = 0;
static int scrollPx = -1;          // -1 = not scrolling
static int scrollLen = 0;
static bool scrollDone = true;
static uint32_t scrollStepAt = 0, scrollEndedAt = 0;
static const uint32_t ALERT_DELAY_MS = 2500;   // show the card normally first
static const uint32_t ALERT_REPEAT_MS = 20000; // single card: scroll again after this
static const uint32_t SCROLL_STEP_MS = 35;     // ~28 px per second

// Interrupts: a high-priority card briefly takes over the screen.
static int interruptIdx = -1;      // card being shown as an interrupt, -1 = none
static char interruptKey[16];
static uint32_t interruptAt = 0, blinkAt = 0;
static bool blinkOn = false;
static const uint32_t INTERRUPT_MS = 12000;
static const uint32_t REPEAT_AFTER_MS = 15UL * 60 * 1000;  // same thing again after this
struct Seen {
  char key[16];
  uint32_t at;
};
static Seen seen[12];
static int seenNext = 0;

// Clock cards show the time live, so redraw when the minute changes.
static int drawnMinute = -1;
static uint32_t orbitDrawnAt = 0;

// Night mode
static int appliedBrightness = -1;  // -1 = re-apply on the next check
static bool panelOff = false;
static uint32_t nightCheckedAt = 0;

uint32_t loopStackFree = 0;  // for the diagnostics on the settings page

static void onSetupPortal(WiFiManager *) {
  displayMessage("WiFi setup", "JOIN WIFI:", SETUP_AP_NAME, "THEN 192.168.4.1");
}

static int pageCount() {
  int panels = displayPanels();
  return max(1, (view.cards.count + panels - 1) / panels);
}

// Longest alert among the cards on the current page, 0 = none.
static int pageAlertLength() {
  int panels = displayPanels(), first = pageIndex * panels, len = 0;
  for (int i = first; i < first + panels && i < view.cards.count; i++)
    if (view.cards.items[i].alert[0]) len = max(len, displayScrollLength(view.cards.items[i].alert));
  return len;
}

static void draw() {
  if (panelOff) return;
  if (interruptIdx >= 0) {
    displaySetScroll(-1);
    displaySetHighlight(blinkOn);
    displayCards(&view.cards.items[interruptIdx], 1, 0, 1);
    displaySetHighlight(false);
    return;
  }
  if (view.cards.count == 0) {
    displayEmpty(view.emptyTitle, view.emptySubtitle, view.emptyDetail, view.cards.ok);
    return;
  }
  int panels = displayPanels(), pages = pageCount();
  pageIndex %= pages;
  int first = pageIndex * panels;
  displaySetScroll(scrollPx);
  displayCards(view.cards.items + first, min(panels, view.cards.count - first), pageIndex, pages);
}

static void showPage(uint32_t now) {
  pageShownAt = now;
  scrollPx = -1;
  scrollLen = pageAlertLength();
  scrollDone = scrollLen == 0;
  draw();
}

static bool recentlySeen(const char *key, uint32_t now) {
  for (const Seen &s : seen)
    if (s.key[0] && !strcmp(s.key, key) && now - s.at < REPEAT_AFTER_MS) return true;
  return false;
}

// Called with fresh data: start an interrupt for the most important new card.
static void checkInterrupts(uint32_t now) {
  if (interruptIdx >= 0) {  // already interrupting: follow the card to its new index
    interruptIdx = -1;
    for (int i = 0; i < view.cards.count; i++)
      if (!strcmp(view.cards.items[i].key, interruptKey)) interruptIdx = i;
    if (interruptIdx < 0) showPage(now);  // it went away
    return;
  }
  int best = -1;
  for (int i = 0; i < view.cards.count; i++) {
    const Card &c = view.cards.items[i];
    if (!c.priority || !c.key[0] || recentlySeen(c.key, now)) continue;
    if (best < 0 || c.priority > view.cards.items[best].priority) best = i;
  }
  if (best < 0) return;
  interruptIdx = best;
  strlcpy(interruptKey, view.cards.items[best].key, sizeof(interruptKey));
  strlcpy(seen[seenNext].key, interruptKey, sizeof(seen[0].key));
  seen[seenNext].at = now;
  seenNext = (seenNext + 1) % (int)(sizeof(seen) / sizeof(seen[0]));
  interruptAt = blinkAt = now;
  blinkOn = true;
  Serial.printf("[main] interrupt: %s\n", interruptKey);
  draw();
}

static bool pageHas(CardLayout layout) {
  int panels = displayPanels(), first = pageIndex * panels;
  for (int i = first; i < first + panels && i < view.cards.count; i++)
    if (view.cards.items[i].layout == layout) return true;
  return false;
}

static bool isNight() {
  if (!settings.nightOn || settings.nightStart == settings.nightEnd) return false;
  time_t t = time(nullptr);
  if (t < 1700000000) return false;  // clock not set yet
  struct tm lt;
  localtime_r(&t, &lt);
  int h = lt.tm_hour, s = settings.nightStart, e = settings.nightEnd;
  return s < e ? (h >= s && h < e) : (h >= s || h < e);
}

static void updateNight(uint32_t now) {
  if (now - nightCheckedAt < 1000 && appliedBrightness >= 0) return;
  nightCheckedAt = now;
  int target = isNight() ? settings.nightBright : settings.brightness;
  if (target == appliedBrightness) return;
  appliedBrightness = target;
  bool off = target == 0;
  if (!off) displaySetBrightness(target);
  if (off != panelOff) {
    panelOff = off;
    if (off) displayOff();
    else showPage(now);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nOverhead " FW_VERSION " starting");

  settingsLoad();
  logosBegin();
  displayBegin();
  displayMessage("Overhead", "CONNECTING...");

  WiFi.mode(WIFI_STA);
  WiFiManager wm;
  wm.setHostname(HOSTNAME);
  wm.setAPCallback(onSetupPortal);
  wm.setConnectTimeout(20);
  // Blocks until Wi-Fi is configured. On first boot (or after "Change Wi-Fi")
  // it opens the Overhead-Setup hotspot with a captive setup page.
  if (!wm.autoConnect(SETUP_AP_NAME)) {
    ESP.restart();
  }
  WiFi.setAutoReconnect(true);
  // Wi-Fi power saving makes the ESP32 sleep through most broadcasts, including
  // the ARP requests other devices send to find it. The LEDs draw far more than
  // the radio anyway, so keep it awake.
  WiFi.setSleep(false);

  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  configTzTime(settings.tz.c_str(), "pool.ntp.org", "time.google.com");  // for night mode
  webBegin();
  feedBegin(settings.provider.c_str(), settings.provider2.c_str());

  // Show where the settings page lives, as a QR code, while the first fetch runs.
  String ip = WiFi.localIP().toString();
  Serial.printf("Settings page: http://%s/\n", ip.c_str());
  displayQR(ip.c_str());
  bootScreenAt = millis();
}

void loop() {
  webLoop();
  uint32_t now = millis();
  loopStackFree = uxTaskGetStackHighWaterMark(nullptr);

  if (settingsChanged) {
    settingsChanged = false;
    feedConfigure(settings.provider.c_str(), settings.provider2.c_str());
    interruptIdx = -1;
    configTzTime(settings.tz.c_str(), "pool.ntp.org", "time.google.com");
    appliedBrightness = -1;  // night settings or brightness may have changed
  }

  // Keep the QR code up for a while after boot. (Compared as a duration: millis()
  // wraps to 0 every 49.7 days, so "now < deadline" would misfire then.)
  if (bootScreen) {
    if (now - bootScreenAt < 15000) return;
    bootScreen = false;
  }
  updateNight(now);

  uint32_t v = feedVersion();
  if (v != viewVersion) {
    bool first = viewVersion == 0;
    viewVersion = v;
    feedRead(view);
    if (first) showPage(now);
    else {
      // Keep the current page (and any scroll) going with the fresh data.
      int len = pageAlertLength();
      if (len && !scrollLen) {  // an alert just appeared on this page
        scrollDone = false;
        pageShownAt = now;
      }
      if (!len) {
        scrollPx = -1;
        scrollDone = true;
      }
      scrollLen = len;
      draw();
    }
    if (!panelOff) checkInterrupts(now);
  }
  if (panelOff) return;

  // An interrupt blinks a border for a few seconds, then normal paging resumes.
  if (interruptIdx >= 0) {
    if (now - interruptAt >= INTERRUPT_MS) {
      interruptIdx = -1;
      showPage(now);
    } else if (now - blinkAt >= 400) {
      blinkAt = now;
      blinkOn = !blinkOn;
      draw();
    }
    return;
  }

  // Clock cards: redraw when the minute changes.
  if (pageHas(LAYOUT_CLOCK)) {
    time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    if (lt.tm_min != drawnMinute) {
      drawnMinute = lt.tm_min;
      draw();
    }
  }
  // Satellite cards: move the dot along its orbit (about a pixel a minute).
  if (pageHas(LAYOUT_SKY) && now - orbitDrawnAt >= 5000) {
    orbitDrawnAt = now;
    draw();
  }

  // Service alert: after the card has been up a moment, scroll it across.
  if (!scrollDone && scrollPx < 0 && now - pageShownAt >= ALERT_DELAY_MS) {
    scrollPx = 0;
    scrollStepAt = now;
  }
  if (scrollPx >= 0 && now - scrollStepAt >= SCROLL_STEP_MS) {
    scrollPx += (now - scrollStepAt) / SCROLL_STEP_MS;
    scrollStepAt = now;
    if (scrollPx > scrollLen) {
      scrollPx = -1;
      scrollDone = true;
      scrollEndedAt = now;
    }
    draw();
  }

  // Next page once the time is up and any alert has finished scrolling.
  uint32_t since = scrollLen ? scrollEndedAt : pageShownAt;
  if (scrollDone && pageCount() > 1 && now - since >= settings.rotateSec * 1000UL) {
    pageIndex++;
    showPage(now);
  } else if (scrollDone && scrollLen && pageCount() == 1 && now - scrollEndedAt >= ALERT_REPEAT_MS) {
    scrollDone = false;  // one card: replay its alert now and then
    pageShownAt = now - ALERT_DELAY_MS;
  }
}
