// PDB bring-up probe, see docs/pdb-spec.md section 8. Prints one report per
// second, forever, so `pio device monitor` can attach at any time.
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s_std.h>
#include <StreamString.h>
#include <driver/gpio.h>
#include <esp_system.h>
#include <math.h>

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
  Serial.printf(" | idle SDA low %.1f%% %lu pulses", 100.0 * low[0] / samples, pulses[0]);
  if (pulses[0] > 1) Serial.printf(" every %lu us", (last_fall - first_fall) / (pulses[0] - 1));
  Serial.printf(", SCL low %.1f%% %lu pulses", 100.0 * low[1] / samples, pulses[1]);
  Serial.printf(", IRQ low %.1f%% %lu pulses (%.2f us/sample) | edges:%s", 100.0 * low[2] / samples, pulses[2],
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
      Serial.printf("  bad readback: %02X %02X %02X %02X\n", k[0], k[1], k[2], k[3]);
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
  Serial.printf(" | imu acc %+.3f %+.3f %+.3f g gyro %+.2f %+.2f %+.2f dps %.1f C", ax, ay, az, gx, gy, gz, t);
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
  Serial.printf("dump 0x%02X:\n", addr);
  for (int r = 0; r < 256; r++) {
    if (r % 16 == 0) Serial.printf("  %02X:", r);
    uint8_t a = 0, b = 0;
    int ea = 1, eb = 1;
    for (int tries = 0; tries < 4 && (ea || eb || a != b); tries++) {
      wait_sda_window();
      ea = rd(addr, r, &a, 1);
      wait_sda_window();
      eb = rd(addr, r, &b, 1);
    }
    if (ea || eb) Serial.print(" --");
    else if (a != b) Serial.print(" ??");
    else Serial.printf(" %02X", a);
    if (r % 16 == 15) Serial.println();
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
    Serial.printf("  address %s\n", ack ? "ACKed" : "not ACKed");
  }
  for (int sec = 0; c == 'q' && sec < 8; sec++) {
    int falls = 0, prev = 1;
    for (uint32_t t0 = millis(); millis() - t0 < 1000;) {
      int v = gpio_get_level(GPIO_NUM_1);
      falls += prev && !v;
      prev = v;
    }
    Serial.printf("  quiet second %d: SDA falls %d\n", sec, falls);
  }
  Serial.printf("experiment %c done\n", c);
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
  Serial.printf("i2s init: %s\n", esp_err_to_name(e));
}

// The ICS-43434 has LR tied to GND, so it talks in the left slot (WS low, even
// samples). The right slot must read exactly 0: MIC_SD has a 100k pull-down.
static void mic_report() {
  static int32_t buf[2048];  // 64 ms of interleaved stereo at 16 kHz
  size_t got = 0;
  i2s_channel_read(mic, buf, sizeof buf, &got, portMAX_DELAY);
  size_t n = got / 4 / 2;
  double mean = 0, var = 0;
  int32_t right_max = 0;
  for (size_t i = 0; i < n; i++) {
    mean += buf[2 * i] >> 8;
    right_max = max(right_max, abs(buf[2 * i + 1]));
  }
  mean /= n;
  for (size_t i = 0; i < n; i++) {
    double d = (buf[2 * i] >> 8) - mean;
    var += d * d;
  }
  double rms = sqrt(var / n);
  Serial.printf(" | mic L %.1f dBFS, R |max| %ld", rms > 0 ? 20 * log10(rms / 8388608.0) : -999.0, (long)right_max);
}

void setup() {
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
  delay(2500);
  Serial.printf("\n=== PDB bring-up, PSRAM %u bytes, reset reason %d ===\n", (unsigned)ESP.getPsramSize(),
                (int)esp_reset_reason());
  Serial.print(boot);
  mic_init();
  int32_t junk[1024];
  size_t got;
  for (int i = 0; i < 8; i++) i2s_channel_read(mic, junk, sizeof junk, &got, portMAX_DELAY);  // mic start-up
}

void loop() {
  int cmd = Serial.read();
  if (cmd == 'd') {
    full_dump(0x52);
    full_dump(0x70);
  } else if (cmd > 0 && strchr("1234q", cmd)) {
    bus_experiment(cmd);
  }
  Serial.printf("t=%6lums", millis());
  scan(Serial);
  idle_bus_report();
  imu_soak();
  mic_report();
  Serial.printf(" | errs nack-addr %lu nack-data %lu other %lu timeout %lu short %lu"
                ", imu frames %lu, known-register readback %lu/%lu bad\n",
                err_count[2], err_count[3], err_count[4], err_count[5], err_count[6], imu_frames, known_bad,
                known_reads);
}
