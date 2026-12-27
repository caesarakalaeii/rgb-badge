// The Bluetooth side of src/core/meet.h: sends this badge's beacon and hands over those it hears.
// It listens a third of the time and leaves the rest of the radio to Wi-Fi. The address is random
// and new each time it starts, so the badge cannot be followed by its hardware address.
#pragma once
#include <Arduino.h>
#include <BLEDevice.h>
#include <host/ble_gap.h>
#include <host/ble_hs_adv.h>
#include "core/meet.h"

#ifndef CONFIG_NIMBLE_ENABLED
#error "BeaconRadio needs the NimBLE build of the BLE library, for its random address"
#endif

class BeaconRadio {
  struct Heard {
    MeetBeacon beacon;
    int dbm;
  };
  static constexpr int QUEUE = 32;
  static constexpr uint16_t ADVERTISE_UNITS = 160;  // of 0.625 ms: 100 ms
  static constexpr uint16_t SCAN_EVERY_UNITS = 144, SCAN_FOR_UNITS = 48;  // 90 ms and 30 ms
  QueueHandle_t heard = nullptr;
  MeetBeacon sent = {};
  bool on = false;

  static int on_event(ble_gap_event *event, void *self) {  // in the Bluetooth task
    if (event->type != BLE_GAP_EVENT_DISC) return 0;
    ble_hs_adv_fields fields;
    Heard h;
    if (ble_hs_adv_parse_fields(&fields, event->disc.data, event->disc.length_data)) return 0;
    if (!fields.mfg_data || !meet_parse(fields.mfg_data, fields.mfg_data_len, h.beacon)) return 0;
    h.dbm = event->disc.rssi;
    xQueueSend(((BeaconRadio *)self)->heard, &h, 0);
    return 0;
  }

  // Not the library's BLEScan: it remembers every device it hears, and a hall is full of them.
  bool listen() {
    ble_gap_disc_params how = {};
    how.itvl = SCAN_EVERY_UNITS, how.window = SCAN_FOR_UNITS;
    how.passive = 1;
    return !ble_gap_disc(BLE_OWN_ADDR_RANDOM, BLE_HS_FOREVER, &how, on_event, this);
  }

  bool advertise() {
    uint8_t raw[MEET_BYTES];
    size_t n = meet_pack(sent, raw);
    BLEAdvertisementData data;
    data.setManufacturerData(String((const char *)raw, n));
    return BLEDevice::getAdvertising()->setAdvertisementData(data);
  }

  bool start() {
    if (!heard) heard = xQueueCreate(QUEUE, sizeof(Heard));
    if (!heard || !BLEDevice::init("")) return false;
    on = true;
    uint8_t address[6];
    esp_fill_random(address, sizeof address);
    address[5] |= 0xC0;  // marks a random static address
    if (!BLEDevice::setOwnAddr(address) || !BLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM)) return false;
    sent.id = esp_random();
    BLEAdvertising *out = BLEDevice::getAdvertising();
    out->setAdvertisementType(BLE_GAP_CONN_MODE_NON);
    out->setScanResponse(false);
    out->setMinInterval(ADVERTISE_UNITS), out->setMaxInterval(ADVERTISE_UNITS);
    return advertise() && out->start() && listen();
  }

 public:
  bool running() const { return on; }

  void stop() {
    if (!on) return;
    ble_gap_disc_cancel();
    BLEDevice::deinit(false);
    xQueueReset(heard);
    on = false;
  }

  // False if Bluetooth would not start; it is off again then.
  bool begin(const char *name) {
    strlcpy(sent.name, name, sizeof sent.name);
    sent.bumps = 0;
    if (start()) return true;
    stop();
    return false;
  }

  // Call each frame: what came in goes to m, and the beacon follows the name and the knocks.
  void poll(Meet &m, const char *name) {
    Heard h;
    while (xQueueReceive(heard, &h, 0)) meet_hear(m, h.beacon, h.dbm);
    if (sent.bumps == m.bumps && !strncmp(sent.name, name, MEET_NAME_MAX)) return;
    sent.bumps = m.bumps;
    strlcpy(sent.name, name, sizeof sent.name);
    advertise();
  }
};
