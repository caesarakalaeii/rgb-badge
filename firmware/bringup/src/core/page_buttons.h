// The three buttons on the settings page (docs/adr/0014), as the badge sees them. A tap can begin and
// end between two frames, so changes wait here and each frame takes one. No Arduino dependency.
#pragma once
#include <cstdint>
#include <cstring>

class PageButtons {
  static constexpr int WAITING_MAX = 8;
  static constexpr uint32_t SILENCE_MS = 1000;  // the page is gone: let go

  uint8_t waiting[WAITING_MAX] = {};
  int waiting_n = 0;
  uint8_t held = 0;
  uint32_t heard_at = 0;

  void drop_if_silent(uint32_t now) {
    if (now - heard_at > SILENCE_MS) waiting_n = 0, held = 0;
  }

 public:
  // The BADGE_* buttons held on the page from now on.
  void change(uint8_t buttons, uint32_t now) {
    drop_if_silent(now);
    if (waiting_n == WAITING_MAX) waiting_n--;
    waiting[waiting_n++] = buttons;
    heard_at = now;
  }

  // Still held. Too late, it does not press them again.
  void still(uint32_t now) {
    drop_if_silent(now);
    if (waiting_n || held) heard_at = now;
  }

  // The buttons held in this frame.
  uint8_t frame(uint32_t now) {
    drop_if_silent(now);
    if (waiting_n) {
      held = waiting[0];
      memmove(waiting, waiting + 1, --waiting_n);
    }
    return held;
  }
};
