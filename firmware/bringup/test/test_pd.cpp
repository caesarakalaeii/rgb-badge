// Host check of src/pd.h:
//   g++ -std=c++17 -Isrc -o /tmp/test_pd test/test_pd.cpp && /tmp/test_pd
#include <cassert>
#include <cmath>
#include <cstdio>
#include "pd.h"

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

  puts("pd.h ok");
}
