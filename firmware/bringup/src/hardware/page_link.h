// The settings page's open connection (docs/adr/0014), a WebSocket on a port of its own: the matrix
// out, the page's buttons in. The server has its own task, so a slow phone never holds up a frame.
//
// The page says: the key, first of all; "n" for the next picture; "0" to "7" for the buttons held
// from now on; "s" while they still are. As it asks for each picture, none pile up on a slow network.
#pragma once
#include <Arduino.h>
#include <esp_http_server.h>
#include <lwip/sockets.h>
#include <atomic>
#include <utility>
#include "core/live_picture.h"
#include "core/page_buttons.h"

class PageLink {
  static constexpr int PORT = 81, VIEWERS = 3, KEY_LENGTH = 16;
  static constexpr uint32_t PICTURE_MS = 100;  // between two pictures
  static constexpr uint32_t REPEAT_MS = 2000;  // an unchanged picture shows that the badge is still there

  struct Viewer {
    int fd = -1;
    bool waits = false;
    uint32_t seen = 0;
  };

  SemaphoreHandle_t lock = xSemaphoreCreateMutex();
  httpd_handle_t server = nullptr;  // under `lock`
  PageButtons held;                 // under `lock`
  char key[KEY_LENGTH + 1] = "";

  httpd_handle_t own = nullptr;  // the server for its own task: still there while it stops
  Viewer viewers[VIEWERS];       // only the server's task uses them
  std::atomic<bool> wanted{false}, behind{false};
  std::atomic<bool> sending{false};  // the server's task reads `picture`; else it is loop()'s
  std::atomic<uint32_t> number{0};
  uint8_t *picture = nullptr, *drawn = nullptr;
  uint32_t looked_at = 0, sent_at = 0;

  Viewer *viewer(int fd) {
    for (Viewer &v : viewers)
      if (v.fd == fd) return &v;
    return nullptr;
  }

  // False ends the connection. Any web site can open one, but only the page can read the key.
  bool answer(int fd, const char *said) {
    Viewer *v = viewer(fd);
    if (!v) {
      if (strcmp(said, key) || !(v = viewer(-1))) return false;
      *v = {fd, false, 0};
      return true;
    }
    if (!said[0] || said[1]) return false;
    if (said[0] == 'n') {
      v->waits = true;
      if (v->seen != number) behind = true;
      wanted = true;
      return true;
    }
    if (said[0] != 's' && (said[0] < '0' || said[0] > '7')) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (said[0] == 's') held.still(millis());
    else held.change(said[0] - '0', millis());
    xSemaphoreGive(lock);
    return true;
  }

  static esp_err_t hear(httpd_req_t *req) {
    char said[KEY_LENGTH + 1] = "";
    httpd_ws_frame_t frame = {};
    if (httpd_ws_recv_frame(req, &frame, 0) != ESP_OK || frame.len >= sizeof said) return ESP_FAIL;
    frame.payload = (uint8_t *)said;
    if (frame.len && httpd_ws_recv_frame(req, &frame, sizeof said - 1) != ESP_OK) return ESP_FAIL;
    return ((PageLink *)req->user_ctx)->answer(httpd_req_to_sockfd(req), said) ? ESP_OK : ESP_FAIL;
  }

  void send_picture() {
    httpd_ws_frame_t frame = {};
    frame.type = HTTPD_WS_TYPE_BINARY, frame.payload = picture, frame.len = LIVE_PICTURE;
    wanted = behind = false;
    for (Viewer &v : viewers) {
      if (v.fd < 0 || !v.waits) continue;
      v.waits = false, v.seen = number;
      if (httpd_ws_send_frame_async(own, v.fd, &frame) != ESP_OK) httpd_sess_trigger_close(own, v.fd);
    }
    sending = false;
  }

  static esp_err_t opened(httpd_handle_t, int fd) {
    const int on = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);
    return ESP_OK;
  }
  static void closed(httpd_handle_t server, int fd) {
    if (Viewer *v = ((PageLink *)httpd_get_global_user_ctx(server))->viewer(fd)) *v = {};
    close(fd);
  }

 public:
  // start() and stop() wait for the server's task: not for loop().
  void start() {
    if (!picture) picture = (uint8_t *)heap_caps_calloc(1, LIVE_PICTURE, MALLOC_CAP_SPIRAM);
    if (!drawn) drawn = (uint8_t *)heap_caps_calloc(1, LIVE_PICTURE, MALLOC_CAP_SPIRAM);
    if (!picture || !drawn) return;
    snprintf(key, sizeof key, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
    httpd_config_t how = HTTPD_DEFAULT_CONFIG();
    how.server_port = PORT, how.max_open_sockets = VIEWERS, how.lru_purge_enable = true;
    how.task_priority = 1, how.core_id = 0, how.stack_size = 6144, how.task_caps = MALLOC_CAP_SPIRAM;
    how.send_wait_timeout = 2, how.recv_wait_timeout = 2, how.keep_alive_enable = true;
    how.open_fn = opened, how.close_fn = closed;
    how.global_user_ctx = this, how.global_user_ctx_free_fn = [](void *) {};  // else it calls free()
    httpd_handle_t started = nullptr;
    if (httpd_start(&started, &how) != ESP_OK) return;
    httpd_uri_t live = {};
    live.uri = "/live", live.method = HTTP_GET, live.handler = hear, live.user_ctx = this, live.is_websocket = true;
    httpd_register_uri_handler(started, &live);
    xSemaphoreTake(lock, portMAX_DELAY);
    server = own = started;
    xSemaphoreGive(lock);
  }

  void stop() {
    xSemaphoreTake(lock, portMAX_DELAY);
    httpd_handle_t ending = server;
    server = nullptr;
    xSemaphoreGive(lock);
    if (ending) httpd_stop(ending);
    wanted = behind = sending = false;
  }

  const char *secret() const { return key; }

  // The BADGE_* buttons held on the page. Once a frame.
  uint8_t buttons() {
    xSemaphoreTake(lock, portMAX_DELAY);
    const uint8_t now = held.frame(millis());
    xSemaphoreGive(lock);
    return now;
  }

  // The frame just drawn, for a page that waits for one.
  void show(BadgeGrb grb) {
    if (!wanted || sending || millis() - looked_at < PICTURE_MS) return;
    looked_at = millis();
    live_pack(grb, drawn);
    const bool changed = memcmp(drawn, picture, LIVE_PICTURE);
    if (!changed && !behind && millis() - sent_at < REPEAT_MS) return;
    if (changed) std::swap(drawn, picture), number++;
    sent_at = millis();
    sending = true;
    xSemaphoreTake(lock, portMAX_DELAY);
    const bool queued = server && httpd_queue_work(server, [](void *self) { ((PageLink *)self)->send_picture(); }, this) == ESP_OK;
    xSemaphoreGive(lock);
    if (!queued) sending = false;
  }
};
