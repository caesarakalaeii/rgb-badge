// The settings page (docs/adr/0014): serves web/ and takes the changes, on the network joined or the
// badge's own. The web server waits seconds for a slow client, so it runs in a task of its own and
// only ever touches copies: loop() trades settings and changes with it in exchange().
#pragma once
#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <web_assets.h>
#include <utility>
#include <vector>
#include "core/config.h"
#include "hardware/page_link.h"

struct PortalSettings {
  BadgeSettings set;
  NetConfig net;
};

// Knows which connection it is serving, so that another task can end one that takes too long: the
// library would wait for a request that trickles in for as long as it does.
class PortalServer : public WebServer {
  SemaphoreHandle_t lock = xSemaphoreCreateMutex();
  int serving = -1;
  uint32_t since = 0;

  void serve(int fd) {
    xSemaphoreTake(lock, portMAX_DELAY);
    serving = fd, since = millis();
    xSemaphoreGive(lock);
  }

 protected:
  NetworkClient &acceptClient() override {
    NetworkClient &client = WebServer::acceptClient();
    if (client) serve(client.fd());
    return client;
  }
  void closeClient() override {
    serve(-1);
    WebServer::closeClient();
  }

 public:
  using WebServer::WebServer;
  ~PortalServer() override { vSemaphoreDelete(lock); }

  void cut_after(uint32_t ms) {
    xSemaphoreTake(lock, portMAX_DELAY);
    if (serving >= 0 && millis() - since > ms) shutdown(serving, SHUT_RDWR), serving = -1;
    xSemaphoreGive(lock);
  }
};

class SetupPortal {
  static constexpr uint32_t STACK = 10240, SETUP_IDLE_MS = 10 * 60000;
  static constexpr uint32_t REQUEST_MS = 10000, LAST_REQUEST_MS = 1000;  // the latter once it is stopping
  static constexpr uint32_t ANSWER_MS = 100;  // for an answer to leave before a change can end the network
  using Changes = std::vector<std::pair<std::string, std::string>>;

  ConfigScenes built_in;
  SemaphoreHandle_t lock = xSemaphoreCreateMutex();
  // Under `lock`:
  PortalSettings now = {};
  Changes changes;
  bool setup = false;
  uint32_t used_at = 0;
  PortalServer *serving = nullptr;

  PageLink link;
  PortalSettings seen;  // the server task's own copy
  char secret[9] = "";  // the password of the badge's own network; only loop() uses it
  bool own_network = false;
  volatile bool alive = false, stopping = false;
  IPAddress address;

  // Only the page itself may ask: another site cannot add the header without being refused by the
  // browser, nor reach the badge by an address (rather than a name of its own that leads here).
  bool from_page(WebServer &web) {
    IPAddress host;
    String name = web.hostHeader();
    if (int port = name.indexOf(':'); port >= 0) name.remove(port);
    name.toLowerCase();
    if (web.header("X-Badge").length() && (host.fromString(name) || name.endsWith(".local"))) return true;
    web.send(403, "text/plain", "Only for the badge's own page");
    return false;
  }

  // Fetches the settings into `seen`. True if SETUP is open.
  bool look() {
    xSemaphoreTake(lock, portMAX_DELAY);
    seen = now;
    const bool open = setup;
    xSemaphoreGive(lock);
    return open;
  }

  void send_settings(WebServer &web, bool setup_open) {
    const std::string json = config_json(seen.set, seen.net, built_in, setup_open);
    web.sendHeader("Cache-Control", "no-store");
    web.sendHeader("X-Link", link.secret());
    web.send(200, "application/json", json.c_str());
  }

  // Tries the changes on the copy, answers, and leaves them for loop().
  void save(WebServer &web) {
    const bool setup_open = look();
    Changes asked;
    for (int i = 0; i < web.args(); i++) {
      if (web.argName(i) == "plain") continue;
      std::string key = web.argName(i).c_str(), value(web.arg(i).c_str(), web.arg(i).length());
      if (!setup_open && config_needs_setup(key)) return web.send(403, "text/plain", "Open SETUP on the badge first.");
      if (!config_apply(seen.set, seen.net, built_in, key, value))
        return web.send(400, "text/plain", "The badge did not accept: " + web.argName(i));
      asked.emplace_back(std::move(key), std::move(value));
    }
    if (!net_passwords_differ(seen.net)) return web.send(400, "text/plain", "The update and streaming passwords must differ.");
    send_settings(web, setup_open);
    delay(ANSWER_MS);
    xSemaphoreTake(lock, portMAX_DELAY);
    for (auto &change : asked) changes.push_back(std::move(change));
    used_at = millis();
    xSemaphoreGive(lock);
  }

  void run() {
    PortalServer web(80);
    DNSServer dns;
    const char *headers[] = {"X-Badge"};
    web.collectHeaders(headers, 1);
    for (const WebAsset &asset : WEB_ASSETS)
      web.on(asset.path, HTTP_GET, [&web, &asset] {
        if (asset.gzipped) web.sendHeader("Content-Encoding", "gzip");
        web.sendHeader("Cache-Control", "no-cache");
        web.sendHeader("X-Frame-Options", "DENY");
        web.send_P(200, asset.type, (PGM_P)asset.data, asset.size);
      });
    web.on("/settings", HTTP_GET, [&web, this] {
      if (from_page(web)) send_settings(web, look());
    });
    web.on("/settings", HTTP_POST, [&web, this] {
      if (from_page(web)) save(web);
    });
    web.onNotFound([&web, this] {
      if (!own_network) return web.send(404, "text/plain", "Not found");
      web.sendHeader("Location", url());  // a phone asking whether there is internet: it opens the page then
      web.send(302, "text/plain", "");
    });
    if (own_network) dns.start(53, "*", address);
    link.start();
    web.begin();
    set_serving(&web);
    while (!stopping) {
      web.handleClient();
      delay(5);
    }
    set_serving(nullptr);
    web.stop();
    link.stop();
    dns.stop();
  }

  void set_serving(PortalServer *web) {
    xSemaphoreTake(lock, portMAX_DELAY);
    serving = web;
    xSemaphoreGive(lock);
  }

  void set_setup(bool open) {
    xSemaphoreTake(lock, portMAX_DELAY);
    setup = open, used_at = millis();
    xSemaphoreGive(lock);
  }

  static void task(void *self) {
    ((SetupPortal *)self)->run();
    ((SetupPortal *)self)->alive = false;
    vTaskDelete(nullptr);
  }

 public:
  explicit SetupPortal(ConfigScenes scenes) : built_in(scenes) {}

  bool running() const { return alive; }
  bool serves(IPAddress at) const { return alive && !stopping && address == at; }

  // False if the last one is still ending, or there is no memory.
  bool start(IPAddress at, bool is_own_network) {
    if (alive) return false;
    address = at, own_network = is_own_network, stopping = false, alive = true;
    if (xTaskCreatePinnedToCore(task, "page", STACK, this, 1, nullptr, 0) != pdPASS) alive = false;
    return alive;
  }
  void stop() { stopping = true; }

  // SETUP: networks and passwords may be changed. The badge's own network gets a new password.
  void open_setup() {
    snprintf(secret, sizeof secret, "%08lu", (unsigned long)(esp_random() % 100000000));
    set_setup(true);
  }
  void close_setup() { set_setup(false); }
  bool setup_over() {
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool over = millis() - used_at > SETUP_IDLE_MS;
    xSemaphoreGive(lock);
    return over;
  }
  uint8_t buttons() { return link.buttons(); }
  void show(BadgeGrb grb) { link.show(grb); }
  const char *password() const { return secret; }
  String url() const { return "http://" + address.toString() + "/"; }

  // Call often, also after stop(): puts what the page changed into the settings, and shows the
  // page what has changed on the badge. True if the page changed something.
  bool exchange(BadgeSettings &set, NetConfig &net) {
    xSemaphoreTake(lock, portMAX_DELAY);
    for (const auto &change : changes) config_apply(set, net, built_in, change.first, change.second);
    const bool changed = !changes.empty();
    changes.clear();
    now.set = set, now.net = net;
    if (serving) serving->cut_after(stopping ? LAST_REQUEST_MS : REQUEST_MS);
    xSemaphoreGive(lock);
    return changed;
  }
};
