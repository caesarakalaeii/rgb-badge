// Host check of src/pd.h, src/led.h and src/spectrum.h:
//   g++ -std=c++17 -Isrc -o /tmp/test_pd test/test_pd.cpp && /tmp/test_pd
#include <cassert>
#include <cmath>
#include <cstdio>
#include "led.h"
#include "pd.h"
#include "spectrum.h"

int main() {
  // Fixed 5 V, 3 A in an SPR slot: detect, fixed, current code 8, 50 x 100 mV.
  Pdo p = pdo_decode(1, 0xA032);
  assert(p.detected && !p.apdo && p.mv == 5000 && p.ma == 3000 && p.current_code == 8);

  // Fixed 28 V, 5 A in an EPR slot: the voltage unit is 200 mV there.
  p = pdo_decode(8, 0xBC8C);
  assert(p.detected && !p.apdo && p.mv == 28000 && p.ma == 5000 && p.current_code == 15);

  // PPS up to 21 V, 5 A: an APDO, which this probe does not request.
  p = pdo_decode(5, 0xFCD2);
  assert(p.detected && p.apdo && p.mv == 21000);

  // An empty slot.
  assert(!pdo_decode(3, 0x0000).detected);

  // Current codes: 1.00 A at 0, 0.25 A steps, and 5.00 A at 15.
  assert(pdo_decode(1, 0x8032).ma == 1000);
  assert(pdo_decode(1, 0x8032 | 14 << 10).ma == 4500);

  // PD_REQMSG: PDO index in 15:12, current code in 11:8, no voltage for a fixed PDO.
  assert(pd_request_fixed(2, 8) == 0x2800);
  assert(pd_request_fixed(8, 15) == 0x8F00);

  // Only offered, fixed PDOs up to 28 V may be requested: the board's VBUS
  // parts stop there, and a 240 W source also offers 36 V (0xBCB4) and 48 V.
  assert(pd_requestable(pdo_decode(2, 0xA05A)));   // 9 V
  assert(pd_requestable(pdo_decode(8, 0xBC8C)));   // 28 V
  assert(!pd_requestable(pdo_decode(9, 0xBCB4)));  // 36 V
  assert(!pd_requestable(pdo_decode(5, 0xFCD2)));  // PPS
  assert(!pd_requestable(pdo_decode(2, 0x205A)));  // not detected

  // The 5 V buck may run only on a contract of 9 V or more, and only while
  // the rail current and the hotter TMP102 stay under the limits given.
  assert(rail_ok(9000, 0.0, 26.0, 1.0, 70.0));
  assert(rail_ok(20000, 1.0, 70.0, 1.0, 70.0));
  assert(!rail_ok(5000, 0.0, 26.0, 1.0, 70.0));   // 5 V contract
  assert(!rail_ok(-50, 0.0, 26.0, 1.0, 70.0));    // AP33772S not answering
  assert(!rail_ok(3276750, 0.0, 26.0, 1.0, 70.0));  // FFFF read off a disturbed bus
  assert(!rail_ok(20000, 1.1, 26.0, 1.0, 70.0));  // too much current
  assert(!rail_ok(20000, 0.0, 70.5, 1.0, 70.0));  // too hot

  // What a contract can feed into the 5 V rail: 90 % of its power, and never
  // more than the buck's 26 A. A register that could not be read arrives
  // negative and gives 0, also when both are negative (a positive product).
  assert(fabs(rail_budget_a(20000, 3000) - 10.8) < 1e-9);
  assert(fabs(rail_budget_a(9000, 3000) - 4.86) < 1e-9);
  assert(fabs(rail_budget_a(28000, 5000) - 25.2) < 1e-9);  // 140 W stays under the rating
  assert(rail_budget_a(48000, 5000) == 26.0);              // 43.2 A, cut to the rating
  assert(rail_budget_a(20000, 0) == 0);
  assert(rail_budget_a(-50, 3000) == 0);   // VREQ not read
  assert(rail_budget_a(20000, -10) == 0);  // IREQ not read
  assert(rail_budget_a(-50, -10) == 0);

  // Eight lanes at once through an 8-bit parallel bus: every LED bit takes
  // four bus bytes of 312.5 ns (3.2 MHz), with lane n on bus bit n-1. All
  // lanes high, then the bit itself twice, then all low: a zero is 312 ns
  // high, a one 937 ns, every bit 1.25 us.
  static uint8_t grb[LANES][LANE_LEDS * 3], slots[LED_SLOT_BYTES];
  assert(LED_SLOT_BYTES == 320 * 24 * 4 + LED_TAIL_BYTES);
  lanes_encode(slots, grb);  // a dark frame
  for (int i = 0; i < 320 * 24 * 4; i += 4)
    assert(slots[i] == 0xFF && !slots[i + 1] && !slots[i + 2] && !slots[i + 3]);
  for (int i = 320 * 24 * 4; i < LED_SLOT_BYTES; i++) assert(!slots[i]);  // the lines end low

  // The top bit of the first byte goes out first: lane 3's first LED with
  // 0x80 there sets bus bit 2 in the first LED bit only.
  grb[2][0] = 0x80;
  // The last bit out is the bottom bit of the last byte: lane 8's last LED.
  grb[7][LANE_LEDS * 3 - 1] = 0x01;
  lanes_encode(slots, grb);
  assert(slots[0] == 0xFF && slots[1] == 0x04 && slots[2] == 0x04 && slots[3] == 0x00);
  assert(slots[4] == 0xFF && slots[5] == 0x00);
  const uint8_t *last = slots + 320 * 24 * 4 - 4;
  assert(last[0] == 0xFF && last[1] == 0x80 && last[2] == 0x80 && last[3] == 0x00);

  // A lane's LEDs take green, red, blue; white at a level is the same byte
  // three times, so lane_white() needs no order.
  lane_white(grb[0], 7);
  assert(grb[0][0] == 7 && grb[0][LANE_LEDS * 3 - 1] == 7);

  // What a lane of 320 LEDs is expected to draw on top of its idle current
  // when all show white at a level: 5.85 mA per colour at full level, as
  // measured, so level 64 adds 1.41 A and a full white lane 5.6 A.
  assert(lane_amps(0) == 0);
  assert(fabs(lane_amps(255) - 5.616) < 1e-9);
  assert(fabs(lane_amps(64) - 1.4095) < 1e-3);
  const int some[LANES] = {16, 0, 0, 0, 0, 0, 0, 64}, none[LANES] = {};
  assert(fabs(lanes_amps(some) - lane_amps(16) - lane_amps(64)) < 1e-9);
  assert(lanes_amps(none) == 0);

  // The microphone's spectrum: 1024 samples at 16 kHz, Hann-windowed, as
  // mean-square per bin, so that a tone's power lands in its octave band
  // whatever its level. A 1 kHz sine of amplitude 0.5 has a mean-square of
  // 0.125; the bands are centred on 31 Hz ... 8 kHz.
  static float x[SPEC_N], acc[SPEC_N / 2 + 1];
  double band[SPEC_BANDS];
  for (int windows = 1; windows <= 2; windows++) {  // the same tone twice: the average stays
    for (int i = 0; i < SPEC_N; i++) x[i] = 0.5f * sinf(2 * M_PI * 1000 * i / SPEC_HZ);
    spectrum_add(x, acc);
    spectrum_bands(acc, windows, band);
    assert(fabs(band[5] - 0.125) < 0.002);  // 1 kHz
    for (int b = 0; b < SPEC_BANDS; b++) assert(b == 5 || band[b] < 1e-5);
    assert(fabs(spectrum_peak_hz(acc) - 1000) < SPEC_HZ / SPEC_N);
  }
  // 125 Hz is the centre of the third band (88 to 177 Hz). A window of
  // 64 ms smears a tone over about 60 Hz, so one nearer a band's edge
  // would show in the neighbour as well.
  for (int i = 0; i < SPEC_N; i++) x[i] = 0.1f * sinf(2 * M_PI * 125 * i / SPEC_HZ);
  for (float &a : acc) a = 0;
  spectrum_add(x, acc);
  spectrum_bands(acc, 1, band);
  assert(fabs(band[2] - 0.005) < 0.0002 && band[1] < 1e-4 && band[3] < 1e-4);

  puts("pd.h, led.h and spectrum.h ok");
}
