// PDB bring-up probe, see docs/pdb-spec.md section 8. Prints one report per
// second, forever, so `pio device monitor` can attach at any time.
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>
#include <StreamString.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <math.h>
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <esp_now.h>
#include <esp_netif_net_stack.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <lwip/sockets.h>
#include <lwip/etharp.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <esp_vfs_fat.h>
#include <diskio_impl.h>
#include <diskio_sdmmc.h>
#include <esp_rom_crc.h>
#include <esp_random.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <Preferences.h>
#include "apps/app_mascot.h"
#include "apps/app_saver.h"
#include "core/badge.h"
#include "core/settings_store.h"
#include "hardware/beacon_radio.h"
#include "hardware/led.h"
#include "hardware/pd.h"
#include "hardware/qr_encode.h"
#include "hardware/setup_portal.h"
#include "hardware/spectrum.h"
#include "hardware/wifi_pick.h"
#include "core/link.h"
// Git-ignored and optional: what a badge starts with until its settings page has saved networks.
// #define WIFI_NETWORKS {"SSID", "password"}, {"SSID", "password"} (at most NET_MAX), #define OTA_PASS "..."
// for updates, and #define STREAM_PASS "..." for the picture stream.
#if __has_include("wifi_secret.h")
#include "wifi_secret.h"
#endif

// Everything the probe prints goes to USB and to the one TCP client on port
// 23, and commands come from either: on a PD charger the USB-C port carries
// no data. The TCP side has no login: whoever reaches port 23 can read the
// board, ask the source for a fixed voltage of at most PD_MAX_MV, and switch
// the 5 V rail on within the limits of rail_ok(). A bench tool for a trusted
// network, so the BADGE build does not open it (docs/adr/0011).
static void rail_off(const char *why);

// Memory that need not be fast, for good: internal RAM is short with Bluetooth, Wi-Fi and Doom's engine in it.
static void *big_buffer(size_t bytes) {
  void *p = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM);
  return p ? p : heap_caps_calloc(1, bytes, MALLOC_CAP_INTERNAL);
}

static WiFiServer server(23);
static Badge ui;  // the badge's mode (see ui_frame())
static BeaconRadio beacons;
static bool link_wanted();
static void link_close();
static bool link_up;
// The badge's own network stays up all the time, and beside it an app can talk to another badge, as both are on
// LINK_CHANNEL (docs/adr/0017). A network it joins has a channel of its own, so there the app comes first.
// The bench build joins whatever the menu's WIFI line says, unless that is OWN.
static bool own_mode() { return ui.set.wifi == BADGE_WIFI_OWN; }
#ifdef BADGE
static bool wifi_wanted() { return ui.setup || own_mode() || (ui.set.wifi && !link_wanted()); }
#else
static bool wifi_wanted() { return own_mode() || !link_wanted(); }
#endif
static struct Console : Stream {
  WiFiClient net;
  Stream &in() { return net.connected() && net.available() ? (Stream &)net : (Stream &)Serial; }
  int available() override { return in().available(); }
  int read() override { return in().read(); }
  int peek() override { return in().peek(); }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    Serial.write(b, n);
    if (net.connected()) net_write(b, n);
    return n;
  }
  // WiFiClient::write() would hold loop() for 10 s if the client stopped reading.
  void net_write(const uint8_t *b, size_t n) {
    static const uint32_t STALL_MS = 500;
    for (uint32_t t0 = millis(); n;) {
      int sent = send(net.fd(), b, n, MSG_DONTWAIT);
      if (sent > 0) {
        b += sent, n -= sent;
        continue;
      }
      if ((sent < 0 && errno != EAGAIN) || millis() - t0 > STALL_MS) return net.stop();
      delay(5);
    }
  }
} con;

// Pictures for the STREAM app (host/stream.py), on their own TCP port: the
// client sends the streaming password and a newline, then frames of "BDG1" and
// 7680 LED levels (red, green, blue for each LED, row by row from the top
// left). A new client replaces the old one; a wrong password or a frame
// without its mark ends the connection. The latest whole frame is kept.
static const uint16_t STREAM_PORT = 7777;
static const size_t STREAM_PICTURE = LED_W * LED_H * 3, STREAM_FRAME = 4 + STREAM_PICTURE;
static uint8_t *stream_picture, *stream_buf;  // both in PSRAM (setup())
static uint32_t stream_at;  // millis() of the last whole frame, 0 before the first
#if defined(STREAM_PASS) && defined(OTA_PASS)
static_assert(__builtin_strcmp(STREAM_PASS, OTA_PASS), "STREAM_PASS is sent in the clear: it must not be OTA_PASS");
#endif
#ifdef OTA_PASS
static_assert(sizeof OTA_PASS > NET_PASS_MIN && sizeof OTA_PASS <= NET_PASS_MAX + 1, "OTA_PASS needs 8 to 63 characters");
#endif
#ifdef STREAM_PASS
static_assert(sizeof STREAM_PASS > NET_PASS_MIN && sizeof STREAM_PASS <= NET_PASS_MAX + 1, "STREAM_PASS needs 8 to 63 characters");
#endif
static NetConfig net_config;
static Preferences settings;
static WiFiServer stream_server(STREAM_PORT);
static WiFiClient stream_client;
static size_t stream_have;
static bool stream_in;  // the password was right

static void stream_poll() {
  if (stream_server.hasClient()) stream_client = stream_server.accept(), stream_have = 0, stream_in = false;
  while (stream_client.connected() && stream_client.available()) {
    if (!stream_in) {  // the password, a byte at a time up to its newline
      int c = stream_client.read();
      if (c != '\n' && stream_have < 64) {
        stream_buf[stream_have++] = (uint8_t)c;
        continue;
      }
      stream_in = c == '\n' && stream_have == strlen(net_config.stream) && !memcmp(stream_buf, net_config.stream, stream_have);
      stream_have = 0;
      if (!stream_in) stream_client.stop();
      continue;
    }
    int n = stream_client.read(stream_buf + stream_have, STREAM_FRAME - stream_have);
    if (n <= 0) break;
    if ((stream_have += n) < STREAM_FRAME) continue;
    stream_have = 0;
    if (memcmp(stream_buf, "BDG1", 4)) {
      stream_client.stop();
      break;
    }
    memcpy(stream_picture, stream_buf + 4, STREAM_PICTURE);
    stream_at = millis() | 1;
  }
}

// The badge's own name on a network, by its hardware address.
static void net_name(char name[SETUP_LINE_MAX + 1]) {
  snprintf(name, SETUP_LINE_MAX + 1, "BADGE-%04X", (unsigned)(ESP.getEfuseMac() >> 32 & 0xFFFF));
}

static bool net_on, net_up, net_own;  // the radio is on; the services are running; it is the badge's own network
static IPAddress net_address() { return net_own ? WiFi.softAPIP() : WiFi.localIP(); }

static const int OTA_STALL_MS = 10000;  // how long an upload may pause; the PC gives up after as long

static void net_services_start() {
#ifndef BADGE
  server.begin();
#endif
  char name[SETUP_LINE_MAX + 1];
  net_name(name);
  if (MDNS.begin(name)) MDNS.addService("http", "tcp", 80);
  if (net_config.stream[0]) stream_server.begin();
  if (net_config.ota[0]) {
    ArduinoOTA.setMdnsEnabled(false);  // it would start the one above again
    ArduinoOTA.setPassword(net_config.ota);
    ArduinoOTA.setTimeout(OTA_STALL_MS);
    ArduinoOTA.onStart([] {
      rail_off("OTA update");  // nothing watches the rail during the upload
      disableLoopWDT();  // the upload holds loop() for some 40 s
      beacons.stop();    // Bluetooth takes radio time and makes Wi-Fi sleep between packets, and each kB waits for an answer
      WiFi.setSleep(false);
    });
    ArduinoOTA.onError([](ota_error_t) { enableLoopWDT(); });  // on success the board restarts
    ArduinoOTA.begin();
  }
  net_up = true;
  con.printf("wifi: %s, %u kB internal RAM left\n", net_address().toString().c_str(),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1000));
}

static void net_services_stop() {
  MDNS.end(), ArduinoOTA.end(), con.net.stop(), server.end(), stream_client.stop(), stream_server.end();
  net_up = false;
}

static void net_stop() {
  if (link_up) link_close();  // it was using the badge's own network's radio
  if (net_up) net_services_stop();
  WiFi.scanDelete();
  if (net_own) WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);  // and the radio off
  WiFi.mode(WIFI_OFF);
  net_on = net_own = false;
  con.println("wifi: off");
}

// The badge's own network, at the same address every time. Its password is made once, with the radio on: only
// then are the ESP32's random numbers good enough for one.
static const int LINK_CHANNEL = 6;  // also of the packets to other badges
static bool own_network() {
  char name[SETUP_LINE_MAX + 1];
  net_name(name);
  if (net_on) net_stop();
  if (link_up) link_close();
  net_on = WiFi.mode(WIFI_AP);
  if (net_on && !net_config.own[0]) {
    net_make_own(net_config, esp_random);
    if (!net_save_own(settings, net_config)) con.println("wifi: own password NOT saved");
  }
  net_own = net_on && WiFi.softAP(name, net_config.own, LINK_CHANNEL);
  if (net_own) con.printf("wifi: own network %s\n", name);
  else if (net_on) net_stop();
  return net_own;
}

// Opens it for WIFI set to OWN. An app that holds the memory it needs starts again, in PSRAM.
static void own_poll() {
  static const uint32_t RETRY_MS = 5000;
  static const size_t OWN_NEEDS = 60000;
  static uint32_t retry_at;
  if (beacons.running() || (int32_t)(millis() - retry_at) < 0) return;  // meet_poll() stops Bluetooth first
  retry_at = millis() + RETRY_MS;
  const bool restart = ui.live && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) < OWN_NEEDS;
  if (restart) badge_stop(ui);
  if (!own_network()) con.println("wifi: own network did NOT start");
  if (restart && !badge_start(ui)) ui.menu = true;
}

static bool net_joining;  // a known network was found, and joining it needs its time

// Joins the strongest known network in range, found by a scan in the background (WiFiMulti's would
// hold the frames for seconds). A link lost for NET_RESCAN_MS scans again, as does a join that does
// not come up.
static void net_join(bool fresh) {
  static const uint32_t NET_RESCAN_MS = 15000;
  static const uint32_t SETUP_RESCAN_MS = 3000;  // somebody is waiting, and one scan easily misses a network in a crowd
  static uint32_t tried_at;
  if (fresh) tried_at = millis() - NET_RESCAN_MS, net_joining = false;
  int16_t scanned = WiFi.scanComplete();
  if (WiFi.status() == WL_CONNECTED) {
    tried_at = millis(), net_joining = true;
  } else if (scanned >= 0) {
    WifiNetwork known[NET_MAX];
    for (int i = 0; i < net_config.n; i++) known[i] = {net_config.nets[i].ssid, net_config.nets[i].pass};
    int best = wifi_pick(known, net_config.n, scanned, [](int i) { return WiFi.SSID(i); }, [](int i) { return WiFi.RSSI(i); });
    net_joining = best >= 0;
    if (net_joining) WiFi.begin(known[best].ssid, known[best].pass), con.printf("wifi: joining %s\n", known[best].ssid);
    WiFi.scanDelete();
    tried_at = millis();
  } else if (scanned != WIFI_SCAN_RUNNING && millis() - tried_at >= (ui.setup && !net_joining ? SETUP_RESCAN_MS : NET_RESCAN_MS)) {
    WiFi.disconnect();  // stops the retries on the old network, the scan needs the radio
    WiFi.scanNetworks(true);
    tried_at = millis();  // and again after the wait if it failed to start
  }
}

// The badge's address on a network it joined: the same one every time (wifi_pin()), so that the page stays
// where it was. The network's own is needed first, to learn the subnet. The badge keeps that one if somebody
// has the fixed one, or if the gateway stops answering: some networks only let addresses through that they gave.
enum NetPin : uint8_t { PIN_LEASE, PIN_FREE, PIN_CHECK, PIN_BACK, PIN_DONE };
static NetPin net_pin;
static volatile bool net_lost;  // the link went down: what comes next may be another network

struct NetArp {
  ip4_addr_t ip;
  bool forget, ask, known;
};
// Whether `ip` has answered an ARP request. forget: earlier answers do not count. ask: sends a request.
static bool net_arp(uint32_t ip, bool forget, bool ask) {
  NetArp arp = {{ip}, forget, ask, false};
  esp_netif_tcpip_exec([](void *ctx) -> esp_err_t {  // lwIP's tables are its own task's
    NetArp &a = *(NetArp *)ctx;
    struct netif *lwip = (struct netif *)esp_netif_get_netif_impl(WiFi.STA.netif());
    if (!lwip) return ESP_FAIL;
    struct eth_addr *mac;
    const ip4_addr_t *found;
    if (a.forget) etharp_cleanup_netif(lwip);
    a.known = etharp_find_addr(lwip, &a.ip, &mac, &found) >= 0;
    if (a.ask && !a.known) etharp_request(lwip, &a.ip);
    return ESP_OK;
  }, &arp);
  return arp.known;
}

static void net_pin_poll() {
  static const uint32_t ASK_MS = 250, FREE_MS = 1000, CHECK_MS = 2000, BACK_MS = 10000;
  static bool fixed;  // the address is not the network's
  static uint32_t since, asked_at;
  static IPAddress pin, gateway;
  auto next = [](NetPin to) { net_pin = to, since = asked_at = millis(); };
  auto lease = [] { WiFi.config(IPAddress(), IPAddress(), IPAddress()), fixed = false; };  // by DHCP again
  if (net_lost) {
    net_lost = false, net_pin = PIN_LEASE;
    if (fixed) lease();
  }
  const uint32_t now = millis(), ip = WiFi.localIP();
  if (net_pin == PIN_DONE || WiFi.status() != WL_CONNECTED) return;
  const bool ask = now - asked_at >= ASK_MS;
  switch (net_pin) {
    case PIN_LEASE:
      if (!ip) return;
      gateway = WiFi.gatewayIP();
      pin = IPAddress(htonl(wifi_pin(ntohl(ip), ntohl(gateway), ntohl(WiFi.subnetMask()), (uint32_t)(ESP.getEfuseMac() >> 32 & 0xFFFF))));
      if (pin == IPAddress(ip) || !(uint32_t)gateway) return next(PIN_DONE);
      net_arp(pin, true, true);
      return next(PIN_FREE);
    case PIN_FREE:
      if (net_arp(pin, false, ask)) {
        con.printf("wifi: %s is taken\n", pin.toString().c_str());
        return next(PIN_DONE);
      }
      if (now - since < FREE_MS) break;
      fixed = true;
      if (!WiFi.config(pin, gateway, WiFi.subnetMask(), WiFi.dnsIP())) return lease(), next(PIN_BACK);
      net_arp(gateway, true, true);
      return next(PIN_CHECK);
    case PIN_CHECK:
      if (net_arp(gateway, false, ask)) return next(PIN_DONE);
      if (now - since < CHECK_MS) break;
      con.printf("wifi: no answer to %s\n", pin.toString().c_str());
      lease();
      return next(PIN_BACK);
    case PIN_BACK:
      if (ip) return next(PIN_DONE);
      if (now - since > BACK_MS) WiFi.disconnect(), next(PIN_LEASE);  // net_join() starts over
      return;
    case PIN_DONE: return;
  }
  if (ask) asked_at = now;
}

static bool net_joined() { return WiFi.status() == WL_CONNECTED && !net_lost && net_pin == PIN_DONE; }  // and the address stays

static void net_join_poll() {
  const bool fresh = !net_on;
  if (fresh) {
    static bool watched;
    if (!watched) watched = WiFi.onEvent([](arduino_event_id_t) { net_lost = true; }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    net_lost = true;  // nothing of the last time stays
    WiFi.mode(WIFI_STA);
    // Modem sleep put 70-90 ms on every round trip, and a streamed frame is more
    // than lwIP's TCP window, so the stream crawled at 3 frames a second. Beside
    // Bluetooth it has to sleep (meet_poll()).
    WiFi.setSleep(beacons.running());
    net_on = true;
  }
  net_join(fresh);
  net_pin_poll();
}

// Call often. On a network while wifi_wanted(), off it when not (the BADGE build's default, docs/adr/0011): the
// badge's own if WIFI is OWN, or if SETUP had to open it. There it starts OTA, the picture stream and, in the
// bench build only, the TCP console; a new client replaces the old one.
static void net_poll() {
  if (!wifi_wanted() || (net_own && !ui.setup && !own_mode())) {
    if (net_on) net_stop();
    return;
  }
  if (!net_own) own_mode() ? own_poll() : net_join_poll();
  if (!net_up && (net_own || (net_on && net_joined()))) net_services_start();
  if (!net_up) return;
  if (net_config.ota[0]) ArduinoOTA.handle();
  if (server.hasClient()) con.net = server.accept();
  if (net_config.stream[0]) stream_poll();
}

static ConfigScenes built_in_scenes() {
  static const char *names[SAVER_BUILT_IN];
  for (int i = 0; i < SAVER_BUILT_IN; i++) names[i] = SAVER_SCENES[i].name;
  return {names, SAVER_BUILT_IN};
}
static SetupPortal portal(built_in_scenes());

static BadgeSettings ui_saved;
static void settings_keep() {
  if (!memcmp(&ui.set, &ui_saved, sizeof ui_saved)) return;
  if (!settings_save(settings, ui.set, ui_saved)) con.println("badge: settings NOT saved");
  ui_saved = ui.set;  // tried once per change, so a failing store is not written 60 times a second
}

// How to get to the page at `at`: while nobody has joined the badge's own network, how to join it.
static void setup_show(IPAddress at, bool join) {
  SetupScreen &screen = ui.screen;
  screen = {};
  if (join) {
    net_name(screen.lines[0]), strcpy(screen.lines[1], "PASSWORD"), strcpy(screen.lines[2], net_config.own);
    con.printf("setup: join %s\n", screen.lines[0]);
    return qr_encode(screen.qr, (String("WIFI:T:WPA;S:") + screen.lines[0] + ";P:" + net_config.own + ";;").c_str(), SETUP_QR_VERSION);
  }
  snprintf(screen.lines[0], sizeof screen.lines[0], "%u.%u.", at[0], at[1]);
  snprintf(screen.lines[1], sizeof screen.lines[1], "%u.%u", at[2], at[3]);
  if (!net_own) strcpy(screen.lines[2], "TOP+BOTTOM"), strcpy(screen.lines[3], "NEW WIFI");  // the two buttons: badge_frame()
  con.printf("setup: %s\n", portal.url().c_str());
  qr_encode(screen.qr, portal.url().c_str(), SETUP_QR_VERSION);
}

// The link in the settings as a QR code, for when the badge is turned upside down.
static void link_qr_make() {
  static char made[sizeof ui.set.link];
  if (!strcmp(made, ui.set.link)) return;
  strcpy(made, ui.set.link);
  qr_encode(ui.link_qr, made, QR_VERSION);
}

static bool setup_again;  // SETUP is to look for a network anew

// What the page changed, on the running badge.
static void page_apply(const BadgeSettings &was, const NetConfig &net_was) {
  if (ui.set.meet != was.meet) meet_begin(ui.meet);
  if (ui.set.app != was.app && ui.live) badge_choose(ui, ui.set.app);
  settings_keep();
  if (!memcmp(&net_config, &net_was, sizeof net_config)) return;
  if (!net_save(settings, net_config)) con.println("page: networks NOT saved");
  if (net_up) net_services_stop(), net_services_start();  // with the new passwords
  if (net_own && !own_mode() && net_config.n && memcmp(net_config.nets, net_was.nets, sizeof net_config.nets)) setup_again = true;  // onto the network just given
}

// The settings page, for as long as the badge is on a network.
static void page_poll() {
  static const uint32_t RETRY_MS = 2000;
  static uint32_t tried_at;
  const bool joined = net_up && net_joined(), reachable = net_own || joined;
  const IPAddress at = net_address();
  const BadgeSettings was = ui.set;
  const NetConfig net_was = net_config;
  if (portal.exchange(ui.set, net_config)) page_apply(was, net_was);
  if (portal.running()) {
    if (!reachable || !portal.serves(at)) portal.stop();
  } else if (reachable && millis() - tried_at > RETRY_MS) {
    tried_at = millis();
    if (portal.start(at, net_own))
      con.printf("page: http://%s, %u kB internal RAM left\n", at.toString().c_str(), (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1000));
  }
}

// SETUP: shows how to reach the page, which may then change networks and passwords too. Without a
// known network for SETUP_JOIN_MS, or with WIFI set to OWN, the badge opens its own; one it is just joining gets SETUP_FINISH_MS
// more. What it shows follows the network: the address once joined, also after the page has given it a
// network. Top and bottom pressed together forget the networks, and it starts again with the badge's own.
static void setup_poll() {
  static const uint32_t SETUP_JOIN_MS = 20000, SETUP_FINISH_MS = 10000;
  static bool open, shown, shown_join;
  static uint32_t since;
  static IPAddress shown_at;
  if (!ui.setup) {
    if (open) portal.close_setup(), open = false;
    return;
  }
  if (!open || ui.setup_reset || setup_again) {
    if (ui.setup_reset) {
      net_forget_all(net_config);
      con.println(net_save(settings, net_config) ? "setup: networks forgotten" : "setup: networks NOT saved");
    }
    if (open && net_on) net_stop();
    if (!open || ui.setup_reset) portal.open_setup();
    open = true, shown = ui.setup_reset = setup_again = false, since = millis();
    setup_begin(ui.screen);
  }
  if (portal.setup_over()) return badge_setup_close(ui);
  if (!net_own) {
    const uint32_t waited = millis() - since;
    if (own_mode()) {
      return;  // net_poll() opens it
    } else if (net_up && net_joined()) {
      since = millis();
    } else if (net_config.n && waited < SETUP_JOIN_MS + (net_joining ? SETUP_FINISH_MS : 0)) {
      if (shown) shown = false, setup_begin(ui.screen);  // the network has gone
      return setup_wait(ui.screen, waited < SETUP_JOIN_MS ? SETUP_JOIN_MS - waited : 0);
    } else if (!own_network()) {
      return badge_setup_close(ui);
    }
  }
  const IPAddress at = net_address();
  if (!portal.serves(at)) return;  // page_poll() starts it
  const bool join = net_own && !WiFi.softAPgetStationNum();
  if (shown && join == shown_join && at == shown_at) return;
  setup_show(at, join);
  shown = true, shown_join = join, shown_at = at;
}

static const uint8_t EXPECTED[] = {0x41, 0x48, 0x49, 0x52, 0x6A};  // INA226, TMP102 x2, AP33772S, IMU
static const uint8_t IMU = 0x6A;
static const int IMU_READS_PER_REPORT = 50;

static i2s_chan_handle_t mic;

// Wire error codes: 2 address NACK, 3 data NACK, 4 other, 5 timeout; 6 = short read.
static uint32_t err_count[7];
static uint32_t imu_frames, known_reads, known_bad;

static int rd(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  int e = Wire.endTransmission(false);
  if (e != 0) return e;
  if (Wire.requestFrom(addr, (uint8_t)n) != n) return 6;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return 0;
}

// WHO_AM_I and CTRL1_XL..CTRL3_C as imu_config() leaves them: constants, so one
// auto-increment read of 0x0F-0x12 must return exactly these bytes whether the
// board lies still or is being handled.
static const uint8_t IMU_KNOWN[] = {0x6A, 0x40, 0x40, 0x74};

// A disturbed bus corrupts writes as well as reads, so retry until the
// readback matches.
static void imu_config(Print &out) {
  const uint8_t regs[][2] = {
      {0x12, 0x74},  // CTRL3_C: BDU, INT1 active low + open drain (releases IRQ), IF_INC
      {0x10, 0x40},  // CTRL1_XL: 104 Hz, +-2 g
      {0x11, 0x40},  // CTRL2_G: 104 Hz, 250 dps
  };
  uint8_t k[4] = {};
  int tries = 0;
  while (tries++ < 20) {
    for (auto &r : regs) {
      Wire.beginTransmission(IMU);
      Wire.write(r[0]);
      Wire.write(r[1]);
      Wire.endTransmission();
    }
    if (!rd(IMU, 0x0F, k, 4) && !memcmp(k, IMU_KNOWN, 4)) break;
  }
  out.printf("imu config: %s after %d tries\n", tries <= 20 ? "ok" : "FAILED", min(tries, 20));
}

static void scan(Print &out) {
  bool seen[128] = {};
  for (uint8_t a = 0x08; a < 0x78; a++) {
    Wire.beginTransmission(a);
    seen[a] = Wire.endTransmission() == 0;
  }
  out.print(" missing:");
  for (uint8_t a : EXPECTED) {
    if (!seen[a]) out.printf(" 0x%02X", a);
    seen[a] = false;
  }
  out.print(" extra:");
  for (uint8_t a = 0x08; a < 0x78; a++)
    if (seen[a]) out.printf(" 0x%02X", a);
}

// A reset in the middle of a read can leave a slave driving SDA low; it then
// ACKs random addresses and corrupts reads until it sees enough clocks.
// Clock it out and send a STOP, as in I2C spec section 3.1.16.
static void bus_recover(Print &out) {
  const int SDA_PIN = 1, SCL_PIN = 2;
  pinMode(SDA_PIN, INPUT_PULLUP);
  pinMode(SCL_PIN, OUTPUT_OPEN_DRAIN);
  int sda_before = digitalRead(SDA_PIN);
  for (int i = 0; i < 9; i++) {
    digitalWrite(SCL_PIN, LOW);
    delayMicroseconds(5);
    digitalWrite(SCL_PIN, HIGH);
    delayMicroseconds(5);
  }
  pinMode(SDA_PIN, OUTPUT_OPEN_DRAIN);
  digitalWrite(SDA_PIN, LOW);
  delayMicroseconds(5);
  digitalWrite(SDA_PIN, HIGH);  // STOP: SDA rises while SCL is high
  delayMicroseconds(5);
  out.printf("bus recovery: SDA was %s\n", sda_before ? "high" : "LOW (slave holding it)");
}

// With the bus idle both lines must sit high. Anything else is a slave or a
// short pulling them low; the pulse spacing says how often. IRQ (GPIO3) is
// sampled too, and the first SDA and IRQ edges are logged with their time in
// the window (S/I, v falling, ^ rising, us) to show whether they line up.
static void idle_bus_report() {
  const uint32_t window_us = 20000;
  uint32_t samples = 0, low[3] = {}, pulses[3] = {}, first_fall = 0, last_fall = 0;
  char edges[256] = "";
  int ne = 0, len = 0;
  int prev[3] = {1, 1, 1};
  uint32_t t0 = micros();
  while (micros() - t0 < window_us) {
    int lv[3] = {gpio_get_level(GPIO_NUM_1), gpio_get_level(GPIO_NUM_2), gpio_get_level(GPIO_NUM_3)};
    samples++;
    for (int i = 0; i < 3; i++) {
      if (!lv[i]) low[i]++;
      if (prev[i] != lv[i] && i != 1 && ne++ < 16)
        len += snprintf(edges + len, sizeof edges - len, " %c%c%lu", i ? 'I' : 'S', lv[i] ? '^' : 'v',
                        micros() - t0);
      if (prev[i] && !lv[i]) {
        pulses[i]++;
        if (i == 0) {
          if (!first_fall) first_fall = micros() - t0;
          last_fall = micros() - t0;
        }
      }
      prev[i] = lv[i];
    }
  }
  con.printf(" | idle SDA low %.1f%% %lu pulses", 100.0 * low[0] / samples, pulses[0]);
  if (pulses[0] > 1) con.printf(" every %lu us", (last_fall - first_fall) / (pulses[0] - 1));
  con.printf(", SCL low %.1f%% %lu pulses", 100.0 * low[1] / samples, pulses[1]);
  con.printf(", IRQ low %.1f%% %lu pulses (%.2f us/sample) | edges:%s", 100.0 * low[2] / samples, pulses[2],
                (double)window_us / samples, edges);
}

static void imu_soak() {
  double ax = 0, ay = 0, az = 0, gx = 0, gy = 0, gz = 0, t = 0;
  for (int i = 0; i < IMU_READS_PER_REPORT; i++) {
    uint8_t k[4], b[14];
    int e = rd(IMU, 0x0F, k, 4);
    if (e) err_count[e]++;
    else if (++known_reads, memcmp(k, IMU_KNOWN, 4)) {
      known_bad++;
      con.printf("  bad readback: %02X %02X %02X %02X\n", k[0], k[1], k[2], k[3]);
    }
    e = rd(IMU, 0x20, b, 14);
    if (e) {
      err_count[e]++;
      continue;
    }
    imu_frames++;
    auto s16 = [&](int lo) { return (int16_t)(b[lo + 1] << 8 | b[lo]); };
    t = 25.0 + s16(0) / 256.0;
    gx = s16(2) * 8.75e-3; gy = s16(4) * 8.75e-3; gz = s16(6) * 8.75e-3;
    ax = s16(8) * 0.061e-3; ay = s16(10) * 0.061e-3; az = s16(12) * 0.061e-3;
    delay(10);
  }
  con.printf(" | imu acc %+.3f %+.3f %+.3f g gyro %+.2f %+.2f %+.2f dps %.1f C", ax, ay, az, gx, gy, gz, t);
}

// Raw bytes of registers 0x00-0x1F, one single-byte read each ("--" = error).
// For the AP33772S at 0x52 these include STATUS 0x01, OPMODE 0x03, CONFIG 0x04,
// SYSTEM 0x06, VOLTAGE 0x11, TEMP 0x13; reading STATUS clears it. Dumping 0x70
// the same way shows whether that undocumented address mirrors the AP33772S.
static void reg_dump(Print &out, uint8_t addr) {
  out.printf("regs 0x%02X:", addr);
  for (uint8_t r = 0; r < 0x20; r++) {
    uint8_t v;
    if (rd(addr, r, &v, 1)) out.print(" --");
    else out.printf(" %02X", v);
  }
  out.println();
}

static const uint8_t PD = 0x52;

// One AP33772S register of 1 or 2 bytes (little-endian), -1 on a bus error.
// For the readings the rail depends on: the AP33772S now and then disturbs a transfer on this
// bus, and one lost read is no reason to cut the power. Values that arrive are never read twice.
static int rd_retry(uint8_t addr, uint8_t reg, uint8_t *buf, size_t n) {
  static const int TRIES = 3;
  int e = 0;
  for (int i = 0; i < TRIES; i++) {
    if (!(e = rd(addr, reg, buf, n))) return 0;
    delay(1);
  }
  return e;
}

static long pd_reg(uint8_t reg, int n) {
  uint8_t b[2] = {};
  return rd_retry(PD, reg, b, n) ? -1 : b[0] | b[1] << 8;
}

// The voltage last negotiated (VREQ, 50 mV per step), negative on a bus error.
static long pd_contract_mv() { return pd_reg(0x14, 2) * 50; }

// The current that goes with it (IREQ, 10 mA per step), negative on a bus error.
static long pd_contract_ma() { return pd_reg(0x15, 2) * 10; }

// The 13 source PDO words, SRCPDO 0x20.
static bool pd_pdos(uint16_t w[13]) {
  uint8_t raw[26];
  if (rd(PD, 0x20, raw, sizeof raw)) return false;
  for (int i = 0; i < 13; i++) w[i] = raw[2 * i] | raw[2 * i + 1] << 8;
  return true;
}

// 'p': what the AP33772S knows about the source. Reading STATUS clears it.
// PD_MSGRLT is printed raw: the datasheet does not document its values.
static void pd_report() {
  uint16_t w[13];
  long status = pd_reg(0x01, 1);
  if (status < 0 || !pd_pdos(w)) {
    con.println("pd: 0x52 does not answer");
    return;
  }
  con.printf("pd: STATUS %02lX OPMODE %02lX PDCONFIG %02lX PD_MSGRLT %02lX | VREQ %ld mV IREQ %ld mA"
             " | VOLTAGE %ld mV CURRENT %ld mA TEMP %ld C\n",
             status, pd_reg(0x03, 1), pd_reg(0x05, 1), pd_reg(0x33, 1), pd_contract_mv(), pd_contract_ma(),
             pd_reg(0x11, 2) * 80, pd_reg(0x12, 1) * 24, pd_reg(0x13, 1));
  for (int i = 1; i <= 13; i++) {
    Pdo p = pdo_decode(i, w[i - 1]);
    if (w[i - 1])
      con.printf("  PDO%d %04X: %s %lu mV, %lu mA%s\n", i, w[i - 1],
                 !p.apdo ? "fixed" : i >= 8 ? "AVS up to" : "PPS up to", (unsigned long)p.mv, (unsigned long)p.ma,
                 p.detected ? "" : " (not detected)");
  }
}

// 'r<n>': ask the source for fixed PDO n at that PDO's full current, for
// example r2. The AP33772S negotiates on its own; the reports that follow
// show the requested and the measured voltage. Nothing above PD_MAX_MV is
// requested: a 240 W source also offers 36 and 48 V.
static void pd_request(int index) {
  uint16_t w[13];
  if (index < 1 || index > 13 || !pd_pdos(w)) {
    con.printf("request: cannot read PDO%d\n", index);
    return;
  }
  Pdo p = pdo_decode(index, w[index - 1]);
  if (!pd_requestable(p)) {
    con.printf("request: PDO%d refused (%04X: not offered, not fixed, or above %d mV)\n", index, w[index - 1],
               (int)PD_MAX_MV);
    return;
  }
  if (p.mv < RAIL_MIN_CONTRACT_MV) rail_off("request below 9 V");  // before VIN falls, not after
  uint16_t msg = pd_request_fixed(index, p.current_code);
  Wire.beginTransmission(PD);
  Wire.write(0x31);
  Wire.write(msg & 0xFF);
  Wire.write(msg >> 8);
  int e = Wire.endTransmission();
  delay(500);
  con.printf("request: PDO%d %lu mV, PD_REQMSG %04X, write %s, PD_MSGRLT %02lX\n", index, (unsigned long)p.mv, msg,
             e ? "FAILED" : "ok", pd_reg(0x33, 1));
}

// Live values for the report line: measured VOUT voltage and current, and
// the voltage last negotiated.
static void pd_line() {
  long v = pd_reg(0x11, 2), i = pd_reg(0x12, 1), req = pd_reg(0x14, 2);
  if (v < 0 || i < 0 || req < 0) con.print(" | pd --");
  else con.printf(" | pd %ld mV %ld mA, requested %ld mV", v * 80, i * 24, req * 50);
}

// The 5 V LED rail. Its buck is off unless GPIO45 is driven high (10k
// pull-down). 'e' turns it on for RAIL_HOLD_MS and has to be repeated to
// keep it on, so a lost console or a crashed host turns it off; 'o' turns
// it off. Every report checks rail_ok() and the INA226 and TMP102 reads,
// and turns the rail off if one of them fails. The current limit boots at
// 1 A, enough without a load; 'a<n>' raises it for the matrix.
static const int BUCK_EN = 45;
static const uint32_t RAIL_HOLD_MS = 30000;
static const double RAIL_MAX_C = 70.0;
static double rail_max_a = 1.0;
static uint32_t rail_until;  // millis() at which the rail goes off
static bool rail_on;
static bool ui_on; // it runs in place of the report
static bool ui_auto = true;  // the BADGE build keeps trying to start it, until 'o' or a picture
static int lane_level[LANES];  // the white level each lane of the matrix shows, 0 = dark (see leds_show())

// The current limit in force: the one asked for, but no more than the
// contract can feed at this moment.
static double rail_limit_a(long contract_mv) { return min(rail_max_a, rail_budget_a(contract_mv, pd_contract_ma())); }

// 'a<n>': set the rail current limit in whole amperes, for example a5.
static void rail_set_limit(long amps) {
  if (amps < 1) {
    con.println("limit: refused, needs 1 A or more, for example a5");
    return;
  }
  rail_max_a = amps;
  con.printf("limit: requested %ld A, effective %.1f A\n", amps, rail_limit_a(pd_contract_mv()));
}

// Rail voltage and current from the INA226 (bus voltage 1.25 mV per step, the
// 1 mOhm shunt 2.5 uV = 2.5 mA per step) and the two TMP102s (0x48 next to
// the buck's MOSFETs, 0x49 away from it, 1/256 C per step). All big-endian.
static bool rail_read(double &volts, double &amps, double tmp[2]) {
  int16_t v[4];
  const uint8_t src[4][2] = {{0x41, 0x02}, {0x41, 0x01}, {0x48, 0x00}, {0x49, 0x00}};
  for (int i = 0; i < 4; i++) {
    uint8_t b[2];
    if (rd_retry(src[i][0], src[i][1], b, 2)) return false;
    v[i] = (int16_t)(b[0] << 8 | b[1]);
  }
  volts = v[0] * 1.25e-3;
  amps = v[1] * 2.5e-3;
  tmp[0] = v[2] / 256.0;
  tmp[1] = v[3] / 256.0;
  return true;
}

static void rail_off(const char *why) {
  digitalWrite(BUCK_EN, LOW);
  pinMode(BUCK_EN, INPUT);
  if (rail_on) con.printf("\nrail OFF: %s\n", why);
  rail_on = ui_on = false;
  badge_end(ui);
  memset(lane_level, 0, sizeof lane_level);  // unpowered LEDs forget
}

// 'e'. Refuses unless rail_ok() holds with the rail still off.
static void rail_enable() {
  double volts, amps, tmp[2];
  long contract = pd_contract_mv();
  if (!rail_read(volts, amps, tmp) || !rail_ok(contract, amps, max(tmp[0], tmp[1]), rail_limit_a(contract), RAIL_MAX_C)) {
    con.printf("rail: not enabled (contract %ld mV, needs %ld or more; sensors must read and be in range)\n", contract,
               RAIL_MIN_CONTRACT_MV);
    return;
  }
  rail_until = millis() + RAIL_HOLD_MS;
  if (rail_on) return;  // only the hold time was extended
  pinMode(BUCK_EN, OUTPUT);
  digitalWrite(BUCK_EN, HIGH);
  rail_on = true;
  delay(100);  // soft start is 6.3 ms
  rail_read(volts, amps, tmp);
  con.printf("rail ON at a %ld mV contract: %.2f V %.2f A after 100 ms\n", contract, volts, amps);
}

// The rail's watchdog: reads its sensors and switches it off if one cannot
// be read, the contract, the current or a temperature is out of bounds, or
// the hold time is over. False if the sensors could not be read.
static bool rail_watch(double &volts, double &amps, double tmp[2], double &limit) {
  if (!rail_read(volts, amps, tmp)) {
    rail_off("INA226 or TMP102 read failed");
    return false;
  }
  long contract = pd_contract_mv();
  limit = rail_limit_a(contract);
  if (rail_on && !rail_ok(contract, amps, max(tmp[0], tmp[1]), limit, RAIL_MAX_C))
    rail_off("contract below 9 V, current or temperature over the limit");
  if (rail_on && (int32_t)(rail_until - millis()) <= 0) rail_off("hold time over");
  return true;
}

// The rail's part of the report line.
static void rail_line() {
  double volts, amps, tmp[2], limit;
  if (!rail_watch(volts, amps, tmp, limit)) {
    con.print(" | rail --");
    return;
  }
  con.printf(" | rail %s %.2f V %.2f A of %.1f A, tmp102 %.1f %.1f C", rail_on ? "ON" : "off", volts, amps, limit,
             tmp[0], tmp[1]);
}

// A stuck AP33772S holds SDA low for 3.3 ms of every 6.4 ms. Waiting for the
// line to come back up puts the next transfer into the free part. On a quiet
// bus this just times out.
static void wait_sda_window() {
  uint32_t t0 = micros();
  while (gpio_get_level(GPIO_NUM_1) && micros() - t0 < 8000) {}
  while (!gpio_get_level(GPIO_NUM_1) && micros() - t0 < 16000) {}
}

// All 256 single-byte registers of one address, sent on request ('d' on the
// serial port). Read-only. Each register is read twice, in two SDA windows,
// and printed only if both reads agree ("??" if not, "--" if there is no ACK).
static void full_dump(uint8_t addr) {
  con.printf("dump 0x%02X:\n", addr);
  for (int r = 0; r < 256; r++) {
    if (r % 16 == 0) con.printf("  %02X:", r);
    uint8_t a = 0, b = 0;
    int ea = 1, eb = 1;
    for (int tries = 0; tries < 4 && (ea || eb || a != b); tries++) {
      wait_sda_window();
      ea = rd(addr, r, &a, 1);
      wait_sda_window();
      eb = rd(addr, r, &b, 1);
    }
    if (ea || eb) con.print(" --");
    else if (a != b) con.print(" ??");
    else con.printf(" %02X", a);
    if (r % 16 == 15) con.println();
  }
}

// Bus experiments on request, to find what knocks a running AP33772S into
// its start-up loop and what lets it out again. Open-drain bit-banging only:
// '1' SCL low 500 ms on the idle bus, '2' SDA low 500 ms, '3' START, both
// lines low 500 ms, STOP, '4' address the AP33772S for a write and stall with
// SCL low for 500 ms, 'q' release both lines for 8 s and count SDA falls.
static void bus_experiment(char c) {
  const int SDA_PIN = 1, SCL_PIN = 2;
  auto low = [](int pin) { pinMode(pin, OUTPUT_OPEN_DRAIN); digitalWrite(pin, LOW); delayMicroseconds(5); };
  auto rel = [](int pin) { pinMode(pin, INPUT); delayMicroseconds(5); };
  Wire.end();
  rel(SDA_PIN);
  rel(SCL_PIN);
  if (c == '1') { low(SCL_PIN); delay(500); rel(SCL_PIN); }
  if (c == '2') { low(SDA_PIN); delay(500); rel(SDA_PIN); }
  if (c == '3') { low(SDA_PIN); low(SCL_PIN); delay(500); rel(SCL_PIN); rel(SDA_PIN); }
  if (c == '4') {
    low(SDA_PIN);
    low(SCL_PIN);
    for (int bit = 7; bit >= 0; bit--) {  // 0x52 << 1, write
      if (0xA4 >> bit & 1) rel(SDA_PIN); else low(SDA_PIN);
      rel(SCL_PIN);
      low(SCL_PIN);
    }
    rel(SDA_PIN);
    rel(SCL_PIN);
    int ack = !digitalRead(SDA_PIN);
    low(SCL_PIN);
    delay(500);
    low(SDA_PIN);
    rel(SCL_PIN);
    rel(SDA_PIN);
    con.printf("  address %s\n", ack ? "ACKed" : "not ACKed");
  }
  for (int sec = 0; c == 'q' && sec < 8; sec++) {
    int falls = 0, prev = 1;
    for (uint32_t t0 = millis(); millis() - t0 < 1000;) {
      int v = gpio_get_level(GPIO_NUM_1);
      falls += prev && !v;
      prev = v;
    }
    con.printf("  quiet second %d: SDA falls %d\n", sec, falls);
  }
  con.printf("experiment %c done\n", c);
  Wire.begin(1, 2, 400000);
}

static void mic_init() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  i2s_std_config_t sc = {
      .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
      .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO),
      .gpio_cfg = {.mclk = I2S_GPIO_UNUSED, .bclk = GPIO_NUM_9, .ws = GPIO_NUM_10,
                   .dout = I2S_GPIO_UNUSED, .din = GPIO_NUM_14, .invert_flags = {}},
  };
  esp_err_t e = i2s_new_channel(&cc, nullptr, &mic);
  if (e == ESP_OK) e = i2s_channel_init_std_mode(mic, &sc);
  if (e == ESP_OK) e = i2s_channel_enable(mic);
  con.printf("i2s init: %s\n", esp_err_to_name(e));
}

static const size_t MIC_BUF_BYTES = 2 * SPEC_N * sizeof(int32_t);
static int32_t *mic_buf;  // 64 ms of interleaved stereo at 16 kHz, in PSRAM (setup())

// The ICS-43434 has LR tied to GND, so it talks in the left slot (WS low, even
// samples). The right slot must read exactly 0: MIC_SD has a 100k pull-down.
static void mic_report() {
  size_t got = 0;
  i2s_channel_read(mic, mic_buf, MIC_BUF_BYTES, &got, portMAX_DELAY);
  size_t n = got / 4 / 2;
  double mean = 0, var = 0;
  int32_t right_max = 0;
  for (size_t i = 0; i < n; i++) {
    mean += mic_buf[2 * i] >> 8;
    right_max = max(right_max, abs(mic_buf[2 * i + 1]));
  }
  mean /= n;
  for (size_t i = 0; i < n; i++) {
    double d = (mic_buf[2 * i] >> 8) - mean;
    var += d * d;
  }
  double rms = sqrt(var / n);
  con.printf(" | mic L %.1f dBFS, R |max| %ld", rms > 0 ? 20 * log10(rms / 8388608.0) : -999.0, (long)right_max);
}

// 's': the microphone's level in octave bands and its strongest frequency,
// averaged over 16 windows of 64 ms. dBFS as in the report line, so a sine
// of full scale reads -3.
static void mic_spectrum() {
  static float *const x = (float *)big_buffer(SPEC_N * sizeof(float)), *const acc = (float *)big_buffer((SPEC_N / 2 + 1) * sizeof(float));
  const int windows = 16;
  memset(acc, 0, (SPEC_N / 2 + 1) * sizeof(float));
  for (int w = 0; w < windows; w++) {
    size_t got = 0;
    i2s_channel_read(mic, mic_buf, MIC_BUF_BYTES, &got, portMAX_DELAY);
    double mean = 0;
    for (int i = 0; i < SPEC_N; i++) mean += mic_buf[2 * i] >> 8;
    mean /= SPEC_N;
    for (int i = 0; i < SPEC_N; i++) x[i] = ((mic_buf[2 * i] >> 8) - mean) / 8388608.0;
    spectrum_add(x, acc);
  }
  double band[SPEC_BANDS], all = 0;
  spectrum_bands(acc, windows, band);
  con.print("spectrum, dBFS:");
  for (int b = 0; b < SPEC_BANDS; b++) {
    con.printf(" %s %.1f", SPEC_LABEL[b], 10 * log10(band[b] + 1e-20));
    all += band[b];
  }
  con.printf(" | all %.1f, strongest at %.0f Hz\n", 10 * log10(all + 1e-20), spectrum_peak_hz(acc));
}

// 'c<MHz>' and 'C<MHz>': the microSD card. 1-bit SD mode on CLK 12, CMD 11,
// D0 13, with 10k pull-ups on the board; no card detect. At the given bus
// clock (0 = 20 MHz, the default speed; 40 = high speed) the probe asks the
// card who it is and reads its first 2 MB for the rate. Then it mounts a FAT
// file system, lists a few names and reads /test.bin, printing its CRC-32
// (the same as Python's zlib.crc32) to compare with what host/sdcard.py put
// there. 'C' also writes 1 MB to /probe.bin, reads it back and deletes it;
// 'c' writes nothing. The FAT library of this build has no exFAT, which is
// what cards above 32 GB are sold with. Blocks for a few seconds.
static uint8_t *sd_buf;  // for the time of a check, in internal RAM, which the driver's DMA needs
static int sd_chunk;     // its bytes: 32 kB, or less if there is no room
static bool sd_buf_take() {
  for (sd_chunk = 32768; sd_chunk >= 4096; sd_chunk /= 2)
    if ((sd_buf = (uint8_t *)heap_caps_malloc(sd_chunk, MALLOC_CAP_DMA))) return true;
  return false;
}
static void sd_buf_drop() {
  free(sd_buf);
  sd_buf = NULL;
}

// Reads a file to its end: its size, CRC-32 and the time the reads took.
static bool sd_file_crc(const char *path, uint32_t *crc, size_t *bytes, uint32_t *us) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) return false;
  *crc = *bytes = *us = 0;
  ssize_t n;
  do {
    uint32_t t0 = micros();
    n = read(fd, sd_buf, sd_chunk);
    *us += micros() - t0;
    if (n > 0) {
      *crc = esp_rom_crc32_le(*crc, sd_buf, n);
      *bytes += n;
    }
  } while (n > 0);
  close(fd);
  return n == 0;
}

static void sd_write_test() {
  const char *path = "/sd/probe.bin";
  const int chunks = (1 << 20) / sd_chunk;
  uint32_t sent = 0, got, us = 0, read_us;
  size_t bytes;
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  bool ok = fd >= 0;
  for (int i = 0; ok && i < chunks; i++) {
    esp_fill_random(sd_buf, sd_chunk);
    sent = esp_rom_crc32_le(sent, sd_buf, sd_chunk);
    uint32_t t0 = micros();
    ok = write(fd, sd_buf, sd_chunk) == sd_chunk;
    us += micros() - t0;
  }
  if (fd >= 0) ok = close(fd) == 0 && ok;
  bool same = ok && sd_file_crc(path, &got, &bytes, &read_us) && got == sent && bytes == (size_t)chunks * sd_chunk;
  unlink(path);
  if (!ok) con.println("sd: writing probe.bin FAILED");
  else con.printf("sd: wrote 1 MB at %.2f MB/s, read back %s\n", (double)chunks * sd_chunk / us, same ? "the same" : "DIFFERENT");
}

// The microSD socket: 1-bit SDMMC.
static sdmmc_slot_config_t sd_slot() {
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.clk = GPIO_NUM_12;
  slot.cmd = GPIO_NUM_11;
  slot.d0 = GPIO_NUM_13;
  slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
  slot.width = 1;
  return slot;
}

static sdmmc_card_t *sd_card;  // mounted at /sd by sd_mount()
static bool sd_used;           // an app may have a file open on it
static const char *sd_error = "";
extern "C" const char *badge_file_error() { return sd_error; }

// What FATFS reads and writes the card with. The driver's own functions take DMA memory from the heap for every
// access that goes to PSRAM, and with Bluetooth and Wi-Fi on there is none: all go through sd_bounce, taken when
// the card is mounted. FATFS lets one task at a time in here.
static const size_t SD_BOUNCE = 4096;
static uint8_t *sd_bounce;
static DRESULT sd_move(uint8_t *in, const uint8_t *out, uint32_t sector, uint32_t n) {
  const size_t size = sd_card->csd.sector_size, most = SD_BOUNCE / size;
  for (uint32_t k; n; n -= k, sector += k) {
    k = min((size_t)n, most);
    if (out) memcpy(sd_bounce, out, k * size), out += k * size;
    if ((out ? sdmmc_write_sectors(sd_card, sd_bounce, sector, k) : sdmmc_read_sectors(sd_card, sd_bounce, sector, k)) != ESP_OK) return RES_ERROR;
    if (in) memcpy(in, sd_bounce, k * size), in += k * size;
  }
  return RES_OK;
}
static const ff_diskio_impl_t SD_IO = {
    [](BYTE) -> DSTATUS { return 0; },
    [](BYTE) -> DSTATUS { return 0; },
    [](BYTE, BYTE *to, DWORD sector, UINT n) { return sd_move(to, NULL, sector, n); },
    [](BYTE, const BYTE *from, DWORD sector, UINT n) { return sd_move(NULL, from, sector, n); },
    [](BYTE, BYTE what, void *answer) {
      if (what == CTRL_SYNC) return RES_OK;
      if (what == GET_SECTOR_COUNT) return *(DWORD *)answer = sd_card->csd.capacity, RES_OK;
      if (what == GET_SECTOR_SIZE) return *(WORD *)answer = sd_card->csd.sector_size, RES_OK;
      return RES_ERROR;
    },
};

static void sd_unmount() {
  esp_vfs_fat_sdcard_unmount("/sd", sd_card);
  heap_caps_free(sd_bounce);
  sd_card = NULL, sd_bounce = NULL;
}

// The card's FAT at /sd, at 40 MHz (4.7 MB/s, docs/pdb-bringup-u2.md). setup() does it before Bluetooth and
// Wi-Fi take the memory it needs; later, this is for a card put in since.
static bool sd_mount() {
  if (sd_card) return true;
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
  sdmmc_slot_config_t slot = sd_slot();
  esp_vfs_fat_sdmmc_mount_config_t mount = VFS_FAT_MOUNT_DEFAULT_CONFIG();  // does not format
  esp_err_t e = ESP_ERR_NO_MEM;
  if ((sd_bounce = (uint8_t *)heap_caps_malloc(SD_BOUNCE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL))) e = esp_vfs_fat_sdmmc_mount("/sd", &host, &slot, &mount, &sd_card);
  if (e == ESP_OK) return ff_diskio_register(ff_diskio_get_pdrv_card(sd_card), &SD_IO), true;
  heap_caps_free(sd_bounce);
  sd_card = NULL, sd_bounce = NULL;
  sd_error = e == ESP_ERR_NO_MEM ? "NO MEMORY" : e == ESP_FAIL ? "NOT FAT32" : "NO CARD";
  con.printf("sd: %s: %s\n", sd_error, esp_err_to_name(e));
  return false;
}
extern "C" int badge_sd_mount() { return sd_used = sd_mount(); }  // for the apps, Doom's too (doom/doomgeneric_badge.c)

// A file from the card for the running app (src/core/badge_app.h), in PSRAM: read once, so that a slow
// card cannot hold up a frame later on.
static uint8_t *file_bytes;
void badge_file_drop() {
  heap_caps_free(file_bytes);
  file_bytes = NULL;
}
const uint8_t *badge_file(const char *name, size_t &bytes) {
  static const size_t MOST = 4 << 20;
  char path[32];
  badge_file_drop();
  if (!badge_sd_mount() || snprintf(path, sizeof path, "/sd/%s", name) >= (int)sizeof path) return NULL;
  const uint32_t t0 = millis();
  int fd = open(path, O_RDONLY);
  const off_t size = fd < 0 ? -1 : lseek(fd, 0, SEEK_END);
  bytes = 0;
  sd_error = fd < 0 && errno == ENOENT ? "" : size <= 0 ? "BAD CARD" : size > (off_t)MOST ? "TOO BIG" : "NO MEMORY";
  if (size > 0 && size <= (off_t)MOST && (file_bytes = (uint8_t *)heap_caps_malloc(size, MALLOC_CAP_SPIRAM))) {
    sd_error = "BAD CARD";
    lseek(fd, 0, SEEK_SET);
    for (ssize_t n; bytes < (size_t)size && (n = read(fd, file_bytes + bytes, size - bytes)) > 0;) bytes += n;
    if (bytes != (size_t)size) badge_file_drop();
  }
  if (fd >= 0) close(fd);
  if (file_bytes) con.printf("sd: %s, %u kB in %lu ms\n", name, (unsigned)(bytes / 1000), (unsigned long)(millis() - t0));
  else con.printf("sd: %s: %s\n", name, *sd_error ? sd_error : "not on the card");
  return file_bytes;
}

// 'F<name> <bytes> <CRC-32>' and a line end: puts a file on the card, over USB (host/sdput.py), as the badge has to
// come apart to change the card. The board says "put: go", then takes chunks of PUT_CHUNK bytes and answers each
// with "put: ok". The file gets its name only once it has been read back right. The rail is off meanwhile:
// nothing would watch it.
static const size_t PUT_CHUNK = 4096;
static bool put_name_ok(const char *s) {  // 8.3, so not a path either
  const size_t dot = strcspn(s, "."), n = strlen(s);
  return dot >= 1 && dot <= 8 && n >= dot + 2 && n <= dot + 4 && strspn(s, "abcdefghijklmnopqrstuvwxyz0123456789_-") == dot &&
         strspn(s + dot + 1, "abcdefghijklmnopqrstuvwxyz0123456789") == n - dot - 1;
}
static const char *put_file(const char *name, uint32_t bytes, uint32_t crc) {  // NULL, or what went wrong
  static const char PART[] = "/sd/put.tmp";
  char path[32];
  snprintf(path, sizeof path, "/sd/%s", name);
  int fd = open(PART, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  if (fd < 0) return "the card cannot be written";
  Serial.println("put: go");
  const char *wrong = NULL;
  for (uint32_t at = 0; at < bytes && !wrong;) {
    const size_t n = min((size_t)(bytes - at), PUT_CHUNK);
    if (Serial.readBytes(sd_buf, n) != n) wrong = "nothing more came";
    else if (write(fd, sd_buf, n) != (ssize_t)n) wrong = "the card is full or failed";
    else at += n, Serial.println("put: ok");
  }
  if (close(fd) && !wrong) wrong = "the card failed";
  uint32_t got, us;
  size_t size;
  if (!wrong && (!sd_file_crc(PART, &got, &size, &us) || size != bytes || got != crc)) wrong = "it reads back wrong";
  if (!wrong && (unlink(path), rename(PART, path))) wrong = "the old file is in use: restart the badge";
  if (wrong) unlink(PART);
  return wrong;
}
static void put_command(const String &line) {
  char name[16];
  unsigned long bytes, crc;
  if (sscanf(line.c_str(), "%15s %lu %lx", name, &bytes, &crc) != 3 || !put_name_ok(name)) return (void)con.println("put: FAILED, not a name of 8.3 small letters, a size and a CRC-32");
  rail_off("a file for the card");
  if (!badge_sd_mount()) return (void)con.println("put: FAILED, no card");
  const char *wrong = "no memory";
  if (Serial.setRxBufferSize(2 * PUT_CHUNK) && sd_buf_take()) {  // in this order: the second takes what it can get
    Serial.setTimeout(5000);
    wrong = put_file(name, bytes, crc);
    Serial.setTimeout(1000);
  }
  Serial.setRxBufferSize(256);  // the usual one: internal RAM is short
  sd_buf_drop();
  if (wrong) con.printf("put: FAILED, %s\n", wrong);
  else con.printf("put: done, %s\n", name);
}

static void sd_check(long mhz, bool write_too) {
  if (sd_card && sd_used) {  // its checks would take the bus from under the mounted card
    con.println("sd: in use until the next reset");
    return;
  }
  if (sd_card) sd_unmount();  // the next app that wants a file mounts it again
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = mhz > 0 ? mhz * 1000 : SDMMC_FREQ_DEFAULT;
  sdmmc_slot_config_t slot = sd_slot();
  if (!sd_buf_take()) {
    con.println("sd: no memory for the buffer");
    return;
  }
  sdmmc_card_t card;
  esp_err_t e = sdmmc_host_init();
  if (e == ESP_OK) e = sdmmc_host_init_slot(host.slot, &slot);
  if (e == ESP_OK) e = sdmmc_card_init(&host, &card);
  if (e == ESP_OK) {
    con.printf("sd: card %.8s, %.1f GB, clock %d kHz of %d asked for\n", card.cid.name,
               (double)card.csd.capacity * card.csd.sector_size / 1e9, card.real_freq_khz, host.max_freq_khz);
    const int sectors = sd_chunk / card.csd.sector_size, chunks = (2 << 20) / sd_chunk;
    uint32_t t0 = micros();
    for (int i = 0; e == ESP_OK && i < chunks; i++) e = sdmmc_read_sectors(&card, sd_buf, i * sectors, sectors);
    if (e == ESP_OK) con.printf("sd: first 2 MB read at %.2f MB/s\n", (double)chunks * sd_chunk / (micros() - t0));
  }
  sdmmc_host_deinit();
  sdmmc_card_t *mounted = NULL;
  if (e != ESP_OK) {
    con.printf("sd: card FAILED: %s\n", esp_err_to_name(e));
  } else {
    esp_vfs_fat_sdmmc_mount_config_t mount = VFS_FAT_MOUNT_DEFAULT_CONFIG();  // does not format
    e = esp_vfs_fat_sdmmc_mount("/sd", &host, &slot, &mount, &mounted);
    if (e != ESP_OK) con.printf("sd: no FAT file system: %s\n", esp_err_to_name(e));
  }
  if (e == ESP_OK) {
    con.print("sd: FAT mounted:");
    DIR *dir = opendir("/sd");
    struct dirent *entry;
    for (int i = 0; dir && i < 8 && (entry = readdir(dir)); i++) con.printf(" %s", entry->d_name);
    if (dir) closedir(dir);
    con.println();
    uint32_t crc, us;
    size_t bytes;
    if (sd_file_crc("/sd/test.bin", &crc, &bytes, &us))
      con.printf("sd: test.bin %u bytes, CRC-32 %08lX, read at %.2f MB/s\n", (unsigned)bytes, (unsigned long)crc, (double)bytes / us);
    else
      con.println("sd: test.bin missing or unreadable");
    if (write_too) sd_write_test();
    esp_vfs_fat_sdcard_unmount("/sd", mounted);
  }
  sd_buf_drop();
}

// DATA1..DATA8 to the matrix connector. Each one feeds a 74AHCT1G125 input
// that has no pull-down, so a floating line can make LEDs show garbage. The
// lines are held low until the first frame goes out ('w', 'l', 'k').
static const uint8_t LED_DATA[] = {4, 5, 6, 7, 15, 16, 17, 18};

// Bring-up step 4: all eight lanes at once through the LCD_CAM peripheral,
// used as an 8-bit parallel bus with DMA (the framework's i80 LCD driver).
// The driver insists on a pin each for the bus's write clock and its D/C
// line, which the LEDs have no use for. Both are given GPIO8, the one pin
// the board leaves unrouted for this; the clock, connected last, is what
// comes out there. A command of -1 makes the driver send the data alone.
//
// The LEDs keep what they were sent, so a frame goes out once. Only with
// the rail on: a data line driven high into the unpowered matrix would feed
// its buffer through the input. The bus is set up at the first frame, not
// at boot, so a failure there cannot keep the board from starting.
static uint8_t led_grb[LANES][LANE_LEDS * 3];
static uint8_t *led_slots;  // the frame as bus bytes, in DMA-capable memory
static esp_lcd_panel_io_handle_t led_io;
static volatile bool led_busy;

static bool leds_done(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t *, void *) {
  led_busy = false;
  return false;
}

static void leds_memory() {
  if (!led_slots) led_slots = (uint8_t *)heap_caps_aligned_calloc(64, 1, LED_SLOT_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
}

static bool leds_begin() {
  if (led_io) return true;
  leds_memory();
  esp_lcd_i80_bus_config_t bus = {};
  bus.dc_gpio_num = 8;
  bus.wr_gpio_num = 8;
  bus.clk_src = LCD_CLK_SRC_DEFAULT;
  for (int lane = 0; lane < LANES; lane++) bus.data_gpio_nums[lane] = LED_DATA[lane];
  bus.bus_width = 8;
  bus.max_transfer_bytes = LED_SLOT_BYTES;
  bus.dma_burst_size = 64;
  esp_lcd_panel_io_i80_config_t io = {};
  io.cs_gpio_num = -1;
  io.pclk_hz = LED_SLOT_HZ;
  io.trans_queue_depth = 1;
  io.on_color_trans_done = leds_done;
  io.lcd_cmd_bits = 8;
  io.lcd_param_bits = 8;
  esp_lcd_i80_bus_handle_t handle;
  esp_err_t e = led_slots ? esp_lcd_new_i80_bus(&bus, &handle) : ESP_ERR_NO_MEM;
  if (e == ESP_OK) e = esp_lcd_new_panel_io_i80(handle, &io, &led_io);
  if (e != ESP_OK) {
    led_io = nullptr;
    con.printf("leds: LCD_CAM set-up FAILED: %s\n", esp_err_to_name(e));
  }
  return e == ESP_OK;
}

// Starts sending led_grb: 9.6 ms of data, which go out on their own. led_grb
// may be changed meanwhile.
static bool leds_start() {
  if (!leds_begin()) return false;
  lanes_encode(led_slots, led_grb);
  led_busy = true;
  esp_err_t e = esp_lcd_panel_io_tx_color(led_io, -1, led_slots, LED_SLOT_BYTES);
  if (e == ESP_OK) return true;
  led_busy = false;
  con.printf("leds: frame FAILED: %s\n", esp_err_to_name(e));
  return false;
}

// Returns when the frame that leds_start() began is out.
static bool leds_wait() {
  for (uint32_t t0 = millis(); led_busy && millis() - t0 < 100;) delay(1);
  if (led_busy) con.println("leds: frame FAILED: not sent in 100 ms");
  return !led_busy;
}

static bool leds_send() { return leds_start() && leds_wait(); }

// Each lane white at its level of 0-255. Refused if the current now, less
// what the lanes take at their present levels, plus what they are expected
// to take at the new ones, is over the limit in force. rail_line() still
// checks what really flows.
static void leds_show(const int level[LANES]) {
  double volts, amps, tmp[2];
  if (!rail_on || !rail_read(volts, amps, tmp)) {
    con.println("leds: refused, the rail is off");
    return;
  }
  double expected = amps - lanes_amps(lane_level) + lanes_amps(level), limit = rail_limit_a(pd_contract_mv());
  if (expected > limit) {
    con.printf("leds: refused, expected to take %.2f A of %.1f A\n", expected, limit);
    return;
  }
  for (int lane = 0; lane < LANES; lane++) lane_white(led_grb[lane], level[lane]);
  if (!leds_send()) return;
  memcpy(lane_level, level, sizeof lane_level);
  con.printf("leds: sent, expected %.2f A of %.1f A\n", expected, limit);
}

// 'w<n>': all eight lanes white at level n of 255, for example w8; w0 is dark.
static void leds_white(long level) {
  if (level < 0 || level > 255) {
    con.println("leds: refused, needs a level of 0 to 255, for example w8");
    return;
  }
  int levels[LANES];
  for (int &l : levels) l = level;
  leds_show(levels);
}

// 'l<n>': lane n of 1-8 alone, white at level 16, the others dark. Lane 1
// is the top eight rows, lane 8 the bottom eight.
static void leds_lane(long lane) {
  if (lane < 1 || lane > LANES) {
    con.println("leds: refused, needs a lane of 1 to 8, for example l3");
    return;
  }
  int levels[LANES] = {};
  levels[lane - 1] = 16;
  leds_show(levels);
}

// 'k': a bar of four LEDs runs down all eight lanes together, from the
// first LED to the last, at 60 frames a second, and leaves the matrix dark.
// A break in a chain or a bad data edge shows as a bar that stops, jumps or
// changes colour. Prints the frame rate reached.
static void leds_chase() {
  if (!rail_on) {
    con.println("leds: refused, the rail is off");
    return;
  }
  int frames = 0;
  uint32_t t0 = micros();
  for (int at = 0; at <= LANE_LEDS; at += 4, frames++) {
    for (int lane = 0; lane < LANES; lane++) {
      lane_white(led_grb[lane], 0);
      if (at < LANE_LEDS) memset(led_grb[lane] + at * 3, 32, 4 * 3);
    }
    if (!leds_send()) return;
    while (micros() - t0 < (frames + 1) * 16667u) {}
  }
  uint32_t us = micros() - t0;
  memset(lane_level, 0, sizeof lane_level);
  con.printf("leds: bar sent down all lanes, %d frames in %lu ms, %.1f per second; now dark\n", frames, us / 1000,
             frames * 1e6 / us);
}

// 'i' and then 7680 bytes: a picture from host/show.py, 40 by 64 LEDs, row
// by row from the top left, red, green and blue of each. It stays until the
// next frame or until the rail goes off, and ends the badge's mode. No colour is
// shown above LED_MAX_LEVEL.
static void leds_image() {
  double lit = 0;
  for (int y = 0; y < LED_H; y++) {
    uint8_t row[LED_W * 3];
    if (con.readBytes(row, sizeof row) != sizeof row) {
      con.println("image: FAILED, the data stopped early");
      return;
    }
    for (int x = 0; x < LED_W; x++) {
      led_set(led_grb, x, y, row + x * 3);
      for (int c = 0; c < 3; c++) lit += led_pixel(led_grb, x, y)[c];
    }
  }
  double volts, amps, tmp[2];
  if (!rail_on || !rail_read(volts, amps, tmp)) {
    con.println("image: refused, the rail is off");
    return;
  }
  // As if nothing were lit now: errs on the safe side.
  double expected = amps + lit * LED_MA_PER_COLOUR / 255 / 1000, limit = rail_limit_a(pd_contract_mv());
  if (expected > limit) {
    con.printf("image: refused, expected to take %.2f A of %.1f A\n", expected, limit);
    return;
  }
  ui_on = ui_auto = false;  // and the BADGE build does not start it again over the picture
  badge_end(ui);
  memset(lane_level, 0, sizeof lane_level);
  if (leds_send()) con.printf("image: shown, its LEDs take %.2f A\n", lit * LED_MA_PER_COLOUR / 255 / 1000);
}

// The badge's mode (src/core/badge.h): the menu and its apps (src/core/apps.h), 60
// frames a second, until 'o' or anything else switches the
// rail off. In an app the three buttons are the app's, and the middle one
// held for 2.5 s opens the menu; there the top and bottom buttons move and
// the middle one chooses. 'u' starts it with the app chosen last, 'm' with
// the mascot, 'f' with the fluid; 'n<0|1>' switches Wi-Fi off or on as the
// menu's WIFI line does; 'b<n>' sets the brightness step (1 to 8,
// 4 as tuned), 'g<n>' the mascot's gamma in tenths (16 = 1.6). The app,
// brightness, sound setting and best scores are kept in NVS. It keeps the rail's hold
// time from running out, checks the rail four times a second and prints a
// line every second. The BADGE build starts it on its own (badge_power()).
static const uint8_t BUTTONS[3] = {0, 47, 48};  // SW1 (also BOOT), SW2, SW3, top to bottom; to ground when pressed
// The accelerometer's x and y against the matrix's, x to the right and y
// down as seen from the front. It reads +1 g on the axis that points up,
// and its +x points to the left edge and its +y to the top edge (measured
// 2026-12-19), so gravity on the matrix is just its x and y.
static const float MATRIX_ACC_X = 1, MATRIX_ACC_Y = 1;

// The radio to another badge (src/core/link.h, docs/adr/0015): packets by ESP-NOW
// broadcast. They come in on another task; link_queue brings them to the loop.
static const uint8_t LINK_ALL[6] = {255, 255, 255, 255, 255, 255};
struct LinkEvent {
  uint32_t at;
  int rssi;
  uint8_t bytes[sizeof(LinkPacket)];
};
static Link link_state;
static QueueHandle_t link_queue;
static bool link_bench;  // link_bench: switched on from the console, without an app

static bool link_wanted() { return !ui.setup && (link_bench || (ui_on && BADGE_APPS[ui.set.app].link)); }

static void link_close() {
  esp_now_deinit();
  if (!net_own) WiFi.mode(WIFI_OFF);
  link_up = false;
  con.println("link: off");
}

static bool link_open() {
  if (!link_queue && !(link_queue = xQueueCreate(16, sizeof(LinkEvent)))) return false;
  xQueueReset(link_queue);
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  esp_now_peer_info_t all = {};
  memcpy(all.peer_addr, LINK_ALL, 6), all.ifidx = net_own ? WIFI_IF_AP : WIFI_IF_STA;
  const bool radio = net_own || (WiFi.mode(WIFI_STA) && esp_wifi_set_channel(LINK_CHANNEL, WIFI_SECOND_CHAN_NONE) == ESP_OK);
  link_up = radio && esp_now_init() == ESP_OK && esp_now_add_peer(&all) == ESP_OK &&
            esp_now_register_recv_cb([](const esp_now_recv_info_t *info, const uint8_t *bytes, int n) {
              LinkEvent e = {millis(), info->rx_ctrl->rssi, {}};
              if (n != sizeof e.bytes) return;
              memcpy(e.bytes, bytes, n);
              xQueueSend(link_queue, &e, 0);
            }) == ESP_OK;
  if (!link_up) {
    link_close();
    con.println("link: the radio did NOT start");
    return false;
  }
  WiFi.setSleep(false);
  link_begin(link_state, (uint32_t)mac[2] << 24 | mac[3] << 16 | mac[4] << 8 | mac[5]);
  con.printf("link: on, %s, channel %d, %u kB internal RAM left\n", link_nick(link_state.id), LINK_CHANNEL,
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1000));
  return true;
}

// Call often, after net_poll(), which has let go of the radio by then.
static void link_poll() {
  static uint32_t retry_at, send_at, self_at;
  if (!link_wanted()) return;
  if (!link_up) {
    // meet_poll() and page_poll() stop these first: Bluetooth needs a Wi-Fi that sleeps, and this one must not; the page's server still uses the network that was joined.
    if (beacons.running() || (portal.running() && !net_own)) return;
    if ((int32_t)(millis() - retry_at) < 0) return;
    retry_at = millis() + 5000;
    if (!link_open()) return;
  }
  Link &l = link_state;
  l.now = millis();
  for (LinkEvent e; xQueueReceive(link_queue, &e, 0);) link_receive(l, e.bytes, sizeof e.bytes, e.rssi, e.at);
  if (l.now - self_at >= 1000) {
    self_at = l.now;
    double volts, amps, tmp[2];
    if (rail_read(volts, amps, tmp)) l.out.temp = (uint8_t)constrain(tmp[0], 0, 255), l.out.watts = (uint8_t)constrain(volts * amps + 0.5, 0, 255);
    l.out.volts = (uint8_t)constrain((pd_contract_mv() + 500) / 1000, 0, 255);
  }
  if (l.out.app && l.now - send_at >= LINK_SEND_MS) {
    send_at = l.now, l.out.clock = link_clock(l);
    esp_now_send(LINK_ALL, (const uint8_t *)&l.out, sizeof l.out);
  }
}

// 'x1': the link without an app, so without the LEDs or a power bank. A line a second: what RADAR shows, for trying distances.
static void link_report() {
  static uint32_t line_at;
  Link &l = link_state;
  const float still[3] = {0, 1, 0};
  if (!link_up) return;
  l.now = millis();
  link_tick(l, LINK_RADAR, ui.set.name, still, false);
  if (l.now - line_at < 1000) return;
  line_at = l.now;
  if (!link_here(l)) return (void)con.printf("link: %s hears nobody\n", link_nick(l.id));
  con.printf("link: %s hears %s at %.0f dBm, is heard at %d dBm, ", link_nick(l.id), link_name(l), l.rssi, l.in.to == l.id ? l.in.heard : 0);
  con.printf("%s, clock %lu\n", LINK_ZONES[l.zone], (unsigned long)link_clock(l));
}

// Memory for the apps: in internal RAM if asked and if that leaves enough
// for Wi-Fi and what the drivers take,
// else in PSRAM. The BADGE build carries Doom's engine (69 kB): with the
// probe's reserve the fluid would land in PSRAM, so with Wi-Fi off it keeps
// back less. Wi-Fi switched on later, over an app in internal RAM, has that
// much less to start with.
void *badge_alloc(size_t bytes, bool fast) {
  size_t reserve = wifi_wanted() || BADGE_APPS[ui.set.app].link ? 55000 : 10000;
  void *p = fast && heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > bytes + reserve ? heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL) : nullptr;
  return p ? p : heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM);
}
void badge_free(void *p) { heap_caps_free(p); }

// app: an index into BADGE_APPS, or -1 for the one chosen last.
static void ui_start(int app) {
  ui_auto = true;
  rail_enable();
  double volts, amps, tmp[2];
  if (!rail_on || !rail_read(volts, amps, tmp)) return;
  double limit = rail_limit_a(pd_contract_mv());
  if (amps + badge_max_amps() > limit) {  // as if nothing were lit now: errs on the safe side
    con.printf("badge: refused, could take %.2f A of %.1f A\n", amps + badge_max_amps(), limit);
    rail_off("badge refused");  // else the BADGE build's retries would keep it on, dark
    return;
  }
  if (app >= 0) ui.set.app = app;
  if (!badge_begin(ui, esp_random())) con.println("badge: no memory for the app, the menu is open");
  memset(lane_level, 0, sizeof lane_level);
  memset(led_grb, 0, sizeof led_grb);
  ui_on = true;
  con.printf("badge: on, %s, light %d, sound %s, %u kB internal RAM left; 'o' ends\n", BADGE_APPS[ui.set.app].name,
             ui.set.brightness, ui.set.sound ? "on" : "off", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1000));
}

// Bluetooth on and off with the MEET setting; while on, the beacons heard go to the badge's mode.
static void meet_poll() {
  if (!ui.set.meet || ui.setup || link_wanted() || own_mode()) {
    if (!beacons.running()) return;
    beacons.stop();
    if (net_on && !net_own) WiFi.setSleep(false);
    return;
  }
  if (!beacons.running()) {
    if (net_own) return;  // SETUP has just closed: its network goes first, or there is hardly any memory
    WiFi.setSleep(true);  // the ESP-IDF aborts if Bluetooth starts beside a Wi-Fi that never sleeps
    const unsigned before = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    const bool restart = ui.live;
    badge_stop(ui);  // Bluetooth needs most of the internal RAM: the app takes what is left, or PSRAM
    const bool ok = beacons.begin(ui.set.name);
    if (restart && !badge_start(ui)) ui.menu = true;
    if (!ok) {
      con.println("meet: Bluetooth did not start");
      ui.set.meet = 0;
      return;
    }
    con.printf("meet: on, %u of %u kB internal RAM left\n", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1000), before / 1000);
  }
  beacons.poll(ui.meet, ui.set.name);
}

// One frame. The frame drawn last time goes out while the next one is drawn.
static void ui_frame() {
  static uint32_t frames, draw_us, since, next, last;
  static float imu[6] = {0, 0, 0, 0, 1, 0}, *const samples = (float *)big_buffer(SPEC_N * sizeof(float));
  if (!leds_start()) return rail_off("badge: no frame");
  uint8_t b[12];
  if (!rd(IMU, 0x22, b, 12))  // gyroscope, 8.75 mdps per step at 250 dps, then accelerometer, 0.061 mg; else: as it was
    for (int i = 0; i < 6; i++) imu[i] = (int16_t)(b[2 * i + 1] << 8 | b[2 * i]) * (i < 3 ? 8.75e-3f : 0.061e-3f);
  size_t got = 0;
  i2s_channel_read(mic, mic_buf, MIC_BUF_BYTES, &got, 0);  // what has come in since the last frame
  // The IMU's x and y point the other way from the matrix's (see MATRIX_ACC_X), so
  // turning about them is the other way round; its z is the matrix's. The
  // accelerometer reads up, not down: that cancels for x and y, and flips z (it
  // reads -0.98 g lying face up, when gravity points out of the back).
  BadgeInput in = {0, {MATRIX_ACC_X * imu[3], MATRIX_ACC_Y * imu[4], -imu[5]}, {-MATRIX_ACC_X * imu[0], -MATRIX_ACC_Y * imu[1], imu[2]},
                   samples, (int)(got / 8), 0, esp_random(), nullptr};
  // A stream counts while frames keep coming; when one starts, its app takes over.
  static bool streaming;
  bool fresh = stream_at && millis() - stream_at < 2000;
  if (fresh) in.picture = stream_picture;
  if (link_up) in.link = &link_state, link_state.now = millis();
  const int stream_app = badge_app_index("STREAM");
  if (fresh && !streaming && !ui.setup && stream_app >= 0 && ui.set.app != stream_app) badge_choose(ui, stream_app);
  streaming = fresh;
  for (int i = 0; i < in.sound_n; i++) samples[i] = (mic_buf[2 * i] >> 8) / 8388608.0f;
  for (int i = 0; i < 3; i++) in.buttons |= !digitalRead(BUTTONS[i]) << i;
  in.page_buttons = portal.buttons();
  link_qr_make();
  uint32_t t0 = micros();
  in.dt = (t0 - last) * 1e-6f;  // badge_frame() keeps it within reason
  last = t0;
  badge_frame(ui, in, led_grb);
  if (!ui.setup) portal.show(led_grb);  // SETUP shows a password
  draw_us += micros() - t0;
  if (!leds_wait()) return rail_off("badge: no frame");
  rail_until = millis() + RAIL_HOLD_MS;
  if (!ui.menu) settings_keep();  // chosen, not while still choosing
  if (++frames % 15 == 0) {
    double volts, amps, tmp[2], limit;
    if (rail_watch(volts, amps, tmp, limit) && frames % 60 == 0) {
      con.printf("badge: %s%s, acc %+.2f %+.2f %+.2f g, gyro %+.0f %+.0f %+.0f dps", ui.menu ? "menu over " : "", BADGE_APPS[ui.set.app].name,
                 in.acc[0], in.acc[1], in.acc[2], in.gyro[0], in.gyro[1], in.gyro[2]);
      con.printf(", light %d, drawn in %.1f ms, %.1f frames/s | rail %s %.2f V %.2f A of %.1f A, tmp102 %.1f %.1f C\n", ui.set.brightness,
                 draw_us / 60e3, 60e6 / (micros() - since), rail_on ? "ON" : "off", volts, amps, limit, tmp[0], tmp[1]);
    }
    if (frames % 60 == 0) draw_us = 0, since = micros();
  }
  while ((int32_t)(micros() - next) < 0) {}
  next = micros() + 16667;
}

#ifdef BADGE
// The BADGE build is the badge itself: Wi-Fi only when the menu switches it
// on, then OTA and the picture stream but no console on port 23
// (docs/adr/0011); else USB only. At boot, and every BADGE_RETRY_MS while the rail
// is off (a source plugged in late, a fault that has cleared), it asks the
// source for its highest fixed contract up to BADGE_PD_MAX_MV, allows the
// rail BADGE_RAIL_A and starts the badge's mode (docs/adr/0008).
static const uint32_t BADGE_PD_MAX_MV = 20000;  // the highest contract run so far (2026-12-17); 28 V awaits a 240 W cable
static const double BADGE_RAIL_A = 6;           // the idle matrix (1.45 A), the fan and badge_max_amps() (2.8 A), with room
static const uint32_t BADGE_RETRY_MS = 10000;

static void badge_power() {
  uint16_t w[13];
  int best = 0;
  uint32_t best_mv = 0;
  bool read = pd_pdos(w);
  for (int i = 1; i <= 13 && read; i++) {
    Pdo p = pdo_decode(i, w[i - 1]);
    if (pd_requestable(p) && p.mv <= BADGE_PD_MAX_MV && p.mv > best_mv) best = i, best_mv = p.mv;
  }
  if (best_mv < RAIL_MIN_CONTRACT_MV) {
    con.println("badge: no contract of 9 V or more on offer (or U2 does not answer)");
    return;
  }
  if (pd_contract_mv() != (long)best_mv) pd_request(best);
  // Until the source delivers it, measured (VOLTAGE, 80 mV per step), not just negotiated: the buck needs 9 V.
  for (uint32_t t0 = millis(); (pd_contract_mv() < RAIL_MIN_CONTRACT_MV || pd_reg(0x11, 2) * 80 < RAIL_MIN_CONTRACT_MV) && millis() - t0 < 2000;)
    delay(50);
  if (pd_reg(0x11, 2) * 80 < RAIL_MIN_CONTRACT_MV) {
    con.printf("badge: VBUS %ld mV after asking for %lu mV\n", pd_reg(0x11, 2) * 80, (unsigned long)best_mv);
    return;
  }
  rail_max_a = BADGE_RAIL_A;
  ui_start(-1);
}
#endif

void setup() {
  stream_picture = (uint8_t *)big_buffer(STREAM_PICTURE), stream_buf = (uint8_t *)big_buffer(STREAM_FRAME);
  mic_buf = (int32_t *)big_buffer(MIC_BUF_BYTES);
  leds_memory();  // before Bluetooth and Wi-Fi can take it
  // A restart from software (OTA, a crash) does not reset the GPIOs, so the
  // buck's enable could still be driven high from before, with nothing
  // watching the rail.
  rail_off("boot");
  for (uint8_t pin : LED_DATA) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  Serial.setTxBufferSize(4096);  // the boot report is longer than the default buffer
  Serial.begin(115200);
  // Boot report is buffered: the host only reopens the CDC port ~2 s after reset.
  StreamString boot;
  Wire.begin(1, 2, 400000);
  boot.print("boot scan:");
  scan(boot);
  boot.println();
  Wire.end();
  bus_recover(boot);
  Wire.begin(1, 2, 400000);
  boot.print("after recovery:");
  scan(boot);
  boot.println();
  reg_dump(boot, 0x52);
  reg_dump(boot, 0x70);
  imu_config(boot);
  for (uint8_t pin : BUTTONS) pinMode(pin, INPUT_PULLUP);
  settings.begin("badge");
  sd_mount();  // before Bluetooth and Wi-Fi can take the memory
  ui.set = settings_load(settings);
  ui_saved = ui.set;
  if (!net_load(settings, net_config)) {
#ifdef WIFI_NETWORKS
    for (const WifiNetwork &known : std::initializer_list<WifiNetwork>{WIFI_NETWORKS})
      if (!net_add(net_config, known.ssid, known.pass)) boot.printf("wifi_secret.h: %s left out, its password is too short or long, or the list is full\n", known.ssid);
#endif
#ifdef OTA_PASS
    net_set_password(net_config.ota, OTA_PASS);
#endif
#ifdef STREAM_PASS
    net_set_password(net_config.stream, STREAM_PASS);
#endif
  }
  delay(2500);
  con.printf("\n=== PDB bring-up, PSRAM %u bytes, reset reason %d ===\n", (unsigned)ESP.getPsramSize(),
                (int)esp_reset_reason());
  con.print(boot);
  mic_init();
  int32_t junk[1024];
  size_t got;
  for (int i = 0; i < 8; i++) i2s_channel_read(mic, junk, sizeof junk, &got, portMAX_DELAY);  // mic start-up
  enableLoopWDT();  // a loop that hangs for 5 s resets the board, which switches the rail off: nothing else would watch it
}

void loop() {
  if (link_up && !link_wanted()) link_close();
  setup_poll();
  net_poll();
  page_poll();
  link_poll();
  int cmd = con.read();
  if (cmd > 0) disableLoopWDT();  // some bench commands block for seconds (d, q, c)
  if (cmd == 'd') {
    full_dump(0x52);
    full_dump(0x70);
  } else if (cmd == 'p') {
    pd_report();
  } else if (cmd == 'r') {
    pd_request(con.parseInt());
  } else if (cmd == 'a') {
    rail_set_limit(con.parseInt());
  } else if (cmd == 'e') {
    rail_enable();
  } else if (cmd == 's') {
    mic_spectrum();
  } else if (cmd == 'c' || cmd == 'C') {
    sd_check(con.parseInt(), cmd == 'C');
  } else if (cmd == 'w') {
    leds_white(con.parseInt());
  } else if (cmd == 'l') {
    leds_lane(con.parseInt());
  } else if (cmd == 'k') {
    leds_chase();
  } else if (cmd == 'u') {
    ui_start(-1);
  } else if (cmd == 'm') {
    ui_start(badge_app_index("MASCOT"));
  } else if (cmd == 'f') {
    ui_start(badge_app_index("FLUID"));
  } else if (cmd == 'i') {
    leds_image();
  } else if (cmd == 'b') {
    ui.set.brightness = constrain(con.parseInt(), 1, BADGE_LEVELS);
    con.printf("badge: light %d of %d\n", ui.set.brightness, BADGE_LEVELS);
  } else if (cmd == 'n') {
    const long mode = con.parseInt();  // constrain() is a macro, which would read it three times
    ui.set.wifi = (uint8_t)constrain(mode, BADGE_WIFI_OFF, BADGE_WIFI_OWN);
  } else if (cmd == 'F') {
    put_command(con.readStringUntil('\n'));
  } else if (cmd == 'x') {
    link_bench = con.parseInt() != 0;
  } else if (cmd == 'h') {
    ui.set.meet = con.parseInt() != 0;
    meet_begin(ui.meet);
  } else if (cmd == 'S') {
    if (ui.setup) badge_setup_close(ui);
    else badge_setup_open(ui);
  } else if (cmd == 'N') {
    String name = con.readStringUntil('\n');
    if (badge_clean_name(ui.set.name, name.c_str(), name.length())) con.printf("badge: name %s\n", ui.set.name);
    else con.println("badge: name refused, nothing in it can be shown");
  } else if (cmd == 'g') {
    mascot_gamma = constrain(con.parseInt() / 10.0f, 1.0f, 3.0f);
    con.printf("badge: mascot gamma %.1f\n", mascot_gamma);
  } else if (cmd == 'o') {
    ui_auto = false;
    rail_off("command");
  } else if (cmd > 0 && strchr("1234q", cmd)) {
    bus_experiment(cmd);
  }
  if (cmd > 0) enableLoopWDT();
#ifdef BADGE
  static uint32_t retry_at;
  if (!ui_on && ui_auto && (int32_t)(millis() - retry_at) >= 0) {
    retry_at = millis() + BADGE_RETRY_MS;
    badge_power();
  }
#endif
  meet_poll();
  if (ui_on) return ui_frame();
  if (link_bench) return link_report();
  con.printf("t=%6lums", millis());
  scan(con);
  idle_bus_report();
  imu_soak();
  mic_report();
  pd_line();
  rail_line();
  con.print(" | lanes");
  for (int level : lane_level) con.printf(" %d", level);
  if (net_up)
    con.printf(" | wifi %s %s %s %d dBm", net_own ? "own" : WiFi.SSID().c_str(), WiFi.macAddress().c_str(), net_address().toString().c_str(), net_own ? 0 : WiFi.RSSI());
  con.printf(" | errs nack-addr %lu nack-data %lu other %lu timeout %lu short %lu"
                ", imu frames %lu, known-register readback %lu/%lu bad\n",
                err_count[2], err_count[3], err_count[4], err_count[5], err_count[6], imu_frames, known_bad,
                known_reads);
}
