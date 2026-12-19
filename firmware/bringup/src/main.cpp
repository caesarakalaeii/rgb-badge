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
#include <esp_heap_caps.h>
#include <esp_lcd_io_i80.h>
#include <esp_lcd_panel_io.h>
#include <driver/sdmmc_host.h>
#include <sdmmc_cmd.h>
#include <esp_vfs_fat.h>
#include <esp_rom_crc.h>
#include <esp_random.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include "led.h"
#include "pd.h"
#include "spectrum.h"
// Git-ignored. Three lines: #define WIFI_SSID "...", WIFI_PASS "...", OTA_PASS "...".
// Without the file the probe builds without Wi-Fi.
#if __has_include("wifi_secret.h")
#include "wifi_secret.h"
#endif

// Everything the probe prints goes to USB and to the one TCP client on port
// 23, and commands come from either: on a PD charger the USB-C port carries
// no data. The TCP side has no login: whoever reaches port 23 can read the
// board, ask the source for a fixed voltage of at most PD_MAX_MV, and switch
// the 5 V rail on within the limits of rail_ok(). A bench tool for a trusted
// network.
static void rail_off(const char *why);
static WiFiServer server(23);
static struct Console : Stream {
  WiFiClient net;
  Stream &in() { return net.connected() && net.available() ? (Stream &)net : (Stream &)Serial; }
  int available() override { return in().available(); }
  int read() override { return in().read(); }
  int peek() override { return in().peek(); }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t *b, size_t n) override {
    Serial.write(b, n);
    if (net.connected()) net.write(b, n);
    return n;
  }
} con;

// Call often. Starts the TCP console and OTA once Wi-Fi is up; a new client
// replaces the old one.
static void net_poll() {
#ifdef WIFI_SSID
  static bool up;
  if (!up && WiFi.status() == WL_CONNECTED) {
    server.begin();
    ArduinoOTA.setPassword(OTA_PASS);
    ArduinoOTA.onStart([] { rail_off("OTA update"); });  // nothing watches the rail during the upload
    ArduinoOTA.begin();
    up = true;
  }
  if (!up) return;
  ArduinoOTA.handle();
  if (server.hasClient()) con.net = server.accept();
#endif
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
static long pd_reg(uint8_t reg, int n) {
  uint8_t b[2] = {};
  return rd(PD, reg, b, n) ? -1 : b[0] | b[1] << 8;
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
    if (rd(src[i][0], src[i][1], b, 2)) return false;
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
  rail_on = false;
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

// The rail's part of the report line, and its watchdog.
static void rail_line() {
  double volts, amps, tmp[2];
  if (!rail_read(volts, amps, tmp)) {
    rail_off("INA226 or TMP102 read failed");
    con.print(" | rail --");
    return;
  }
  long contract = pd_contract_mv();
  double limit = rail_limit_a(contract);
  if (rail_on && !rail_ok(contract, amps, max(tmp[0], tmp[1]), limit, RAIL_MAX_C))
    rail_off("contract below 9 V, current or temperature over the limit");
  if (rail_on && (int32_t)(rail_until - millis()) <= 0) rail_off("hold time over");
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

static int32_t mic_buf[2 * SPEC_N];  // 64 ms of interleaved stereo at 16 kHz

// The ICS-43434 has LR tied to GND, so it talks in the left slot (WS low, even
// samples). The right slot must read exactly 0: MIC_SD has a 100k pull-down.
static void mic_report() {
  size_t got = 0;
  i2s_channel_read(mic, mic_buf, sizeof mic_buf, &got, portMAX_DELAY);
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
  static float x[SPEC_N], acc[SPEC_N / 2 + 1];
  const int windows = 16;
  memset(acc, 0, sizeof acc);
  for (int w = 0; w < windows; w++) {
    size_t got = 0;
    i2s_channel_read(mic, mic_buf, sizeof mic_buf, &got, portMAX_DELAY);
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
static const int SD_CHUNK = 32768;
alignas(4) static uint8_t sd_buf[SD_CHUNK];  // static, so in internal RAM, which the driver's DMA needs

// Reads a file to its end: its size, CRC-32 and the time the reads took.
static bool sd_file_crc(const char *path, uint32_t *crc, size_t *bytes, uint32_t *us) {
  int fd = open(path, O_RDONLY);
  if (fd < 0) return false;
  *crc = *bytes = *us = 0;
  ssize_t n;
  do {
    uint32_t t0 = micros();
    n = read(fd, sd_buf, SD_CHUNK);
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
  const int chunks = 32;  // 1 MB
  uint32_t sent = 0, got, us = 0, read_us;
  size_t bytes;
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
  bool ok = fd >= 0;
  for (int i = 0; ok && i < chunks; i++) {
    esp_fill_random(sd_buf, SD_CHUNK);
    sent = esp_rom_crc32_le(sent, sd_buf, SD_CHUNK);
    uint32_t t0 = micros();
    ok = write(fd, sd_buf, SD_CHUNK) == SD_CHUNK;
    us += micros() - t0;
  }
  if (fd >= 0) ok = close(fd) == 0 && ok;
  bool same = ok && sd_file_crc(path, &got, &bytes, &read_us) && got == sent && bytes == (size_t)chunks * SD_CHUNK;
  unlink(path);
  if (!ok) con.println("sd: writing probe.bin FAILED");
  else con.printf("sd: wrote 1 MB at %.2f MB/s, read back %s\n", (double)chunks * SD_CHUNK / us, same ? "the same" : "DIFFERENT");
}

static void sd_check(long mhz, bool write_too) {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.max_freq_khz = mhz > 0 ? mhz * 1000 : SDMMC_FREQ_DEFAULT;
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.clk = GPIO_NUM_12;
  slot.cmd = GPIO_NUM_11;
  slot.d0 = GPIO_NUM_13;
  slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
  slot.width = 1;
  sdmmc_card_t card;
  esp_err_t e = sdmmc_host_init();
  if (e == ESP_OK) e = sdmmc_host_init_slot(host.slot, &slot);
  if (e == ESP_OK) e = sdmmc_card_init(&host, &card);
  if (e == ESP_OK) {
    con.printf("sd: card %.8s, %.1f GB, clock %d kHz of %d asked for\n", card.cid.name,
               (double)card.csd.capacity * card.csd.sector_size / 1e9, card.real_freq_khz, host.max_freq_khz);
    const int sectors = SD_CHUNK / card.csd.sector_size, chunks = 64;  // 2 MB
    uint32_t t0 = micros();
    for (int i = 0; e == ESP_OK && i < chunks; i++) e = sdmmc_read_sectors(&card, sd_buf, i * sectors, sectors);
    if (e == ESP_OK) con.printf("sd: first 2 MB read at %.2f MB/s\n", (double)chunks * SD_CHUNK / (micros() - t0));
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

static bool leds_begin() {
  if (led_io) return true;
  if (!led_slots) led_slots = (uint8_t *)heap_caps_aligned_calloc(64, 1, LED_SLOT_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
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

// Sends led_grb. 9.6 ms of data; returns when it is out.
static bool leds_send() {
  if (!leds_begin()) return false;
  lanes_encode(led_slots, led_grb);
  led_busy = true;
  esp_err_t e = esp_lcd_panel_io_tx_color(led_io, -1, led_slots, LED_SLOT_BYTES);
  for (uint32_t t0 = millis(); e == ESP_OK && led_busy && millis() - t0 < 100;) delay(1);
  if (e != ESP_OK || led_busy) con.printf("leds: frame FAILED: %s\n", e != ESP_OK ? esp_err_to_name(e) : "not sent in 100 ms");
  return e == ESP_OK && !led_busy;
}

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

void setup() {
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
#ifdef WIFI_SSID
  WiFi.begin(WIFI_SSID, WIFI_PASS);
#endif
  delay(2500);
  con.printf("\n=== PDB bring-up, PSRAM %u bytes, reset reason %d ===\n", (unsigned)ESP.getPsramSize(),
                (int)esp_reset_reason());
  con.print(boot);
  mic_init();
  int32_t junk[1024];
  size_t got;
  for (int i = 0; i < 8; i++) i2s_channel_read(mic, junk, sizeof junk, &got, portMAX_DELAY);  // mic start-up
}

void loop() {
  net_poll();
  int cmd = con.read();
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
  } else if (cmd == 'o') {
    rail_off("command");
  } else if (cmd > 0 && strchr("1234q", cmd)) {
    bus_experiment(cmd);
  }
  con.printf("t=%6lums", millis());
  scan(con);
  idle_bus_report();
  imu_soak();
  mic_report();
  pd_line();
  rail_line();
  con.print(" | lanes");
  for (int level : lane_level) con.printf(" %d", level);
  if (WiFi.status() == WL_CONNECTED)
    con.printf(" | wifi %s %s %d dBm", WiFi.macAddress().c_str(), WiFi.localIP().toString().c_str(), WiFi.RSSI());
  con.printf(" | errs nack-addr %lu nack-data %lu other %lu timeout %lu short %lu"
                ", imu frames %lu, known-register readback %lu/%lu bad\n",
                err_count[2], err_count[3], err_count[4], err_count[5], err_count[6], imu_frames, known_bad,
                known_reads);
}
