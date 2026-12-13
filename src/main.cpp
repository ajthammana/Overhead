// Overhead: shows live data (nearby flights by default) on a 64x32 HUB75
// LED panel. The data source is a pluggable Provider; see registry.cpp.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include <ESPmDNS.h>
#include "config.h"
#include "settings.h"
#include "display.h"
#include "logos.h"
#include "registry.h"
#include "web.h"

// Arduino runs loop() on an 8 KB stack. A fetch puts the TLS handshake, the
// parsed flight list and a couple of card lists on it at once, which is too
// close to the edge: overflowing it reboots the board. Give it room.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

CardList currentCards;

static Provider *provider = nullptr;
static String providerId;

static uint32_t lastFetch = 0;
static uint32_t lastRotate = 0;
static uint32_t showIpUntil = 0;
static int pageIndex = 0;
static bool haveFetched = false;

static void onSetupPortal(WiFiManager *) {
  displayMessage("WiFi setup", "JOIN WIFI:", SETUP_AP_NAME, "THEN 192.168.4.1");
}

// Swap the active provider when the settings page picks a different one.
static void ensureProvider() {
  if (provider && providerId == settings.provider) return;
  delete provider;
  provider = createProvider(settings.provider.c_str());
  if (!provider) {  // unknown id in flash: fall back to the default
    settings.provider = defaultProviderId();
    provider = createProvider(settings.provider.c_str());
  }
  providerId = settings.provider;
  currentCards = CardList();
  pageIndex = 0;
  haveFetched = false;
  Serial.printf("[main] provider: %s\n", providerId.c_str());
}

static void render() {
  if (currentCards.count == 0) {
    char detail[24];
    provider->emptyDetail(detail, sizeof(detail));
    displayEmpty(provider->emptyTitle(), provider->emptySubtitle(), detail, currentCards.ok);
    return;
  }
  // One card per panel; with more cards than panels, rotate through pages.
  int panels = displayPanels();
  int pages = (currentCards.count + panels - 1) / panels;
  pageIndex %= pages;
  int first = pageIndex * panels;
  displayCards(currentCards.items + first, min(panels, currentCards.count - first), pageIndex, pages);
}

static void refresh() {
  static CardList fresh;  // static: keeps it off the loop stack
  fresh = CardList();
  if (provider->fetch(fresh)) {
    currentCards = fresh;
  } else {
    currentCards.ok = false;  // keep showing the last good list
  }
  haveFetched = true;
  Serial.printf("[main] %d shown, %d matched, ok=%d\n",
                currentCards.count, currentCards.total, currentCards.ok);
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nOverhead starting");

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
  // the ARP requests other devices send to find it. Wired PCs often still get
  // through, but phones on Wi-Fi time out. The LEDs draw far more than the
  // radio anyway, so keep it awake.
  WiFi.setSleep(false);

  if (MDNS.begin(HOSTNAME)) MDNS.addService("http", "tcp", 80);
  webBegin();
  ensureProvider();

  // Show where the settings page lives for a few seconds.
  String ip = WiFi.localIP().toString();
  Serial.printf("Settings page: http://%s/\n", ip.c_str());
  displayMessage("Settings", "OPEN IN BROWSER:", ip.c_str());
  showIpUntil = millis() + 10000;
}

void loop() {
  webLoop();
  uint32_t now = millis();

  if (now < showIpUntil) return;  // keep the IP on screen briefly after boot

  if (settingsChanged) {
    settingsChanged = false;
    ensureProvider();
    haveFetched = false;  // location/units may have changed: refetch now
  }

  if (!haveFetched || now - lastFetch >= provider->pollIntervalMs()) {
    refresh();
    lastFetch = millis();
    lastRotate = millis();
    render();
    return;
  }

  if (currentCards.count > displayPanels() && now - lastRotate >= settings.rotateSec * 1000UL) {
    pageIndex++;
    lastRotate = now;
    render();
  }
}
