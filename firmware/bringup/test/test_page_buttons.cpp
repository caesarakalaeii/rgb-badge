// g++ -std=c++17 -O2 -Wall -Wextra -Isrc -o /tmp/test_page_buttons test/test_page_buttons.cpp && /tmp/test_page_buttons
// Host check of src/core/page_buttons.h.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include "core/page_buttons.h"

int main() {
  PageButtons b;
  assert(b.frame(0) == 0);
  // A tap that is over before the next frame still shows in one, and so do two.
  b.change(1, 100), b.change(0, 101), b.change(1, 102), b.change(0, 103);
  for (int expected : {1, 0, 1, 0, 0}) assert(b.frame(110) == expected);
  // Held for as long as the page says so.
  b.change(2, 1000);
  for (uint32_t t = 1000; t < 6000; t += 10) {
    if (t % 500 == 0) b.still(t);
    assert(b.frame(t) == 2);
  }
  // Silence lets go, and the page speaking up again does not press it once more.
  assert(b.frame(7000) == 0);
  b.still(7010);
  assert(b.frame(7020) == 0);
  // Taps nobody took in time are gone.
  b.change(4, 8000), b.change(0, 8001);
  assert(b.frame(20000) == 0);
  // Too many at once: the last change counts.
  for (int i = 0; i < 50; i++) b.change(i % 2 ? 0 : 7, 21000);
  for (int i = 0; i < 20; i++) b.frame(21000);
  assert(b.frame(21000) == 0);
  // The clock wraps.
  b.change(1, UINT32_MAX - 10);
  assert(b.frame(20) == 1 && b.frame(2000) == 0);
  puts("page buttons ok");
}
