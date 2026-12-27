// Makes the QR codes of src/core/qr.h.
#pragma once
#include <qrcode.h>
#include "core/qr.h"

// None (n is 0) if the text does not fit into the version.
inline void qr_encode(QrCode &code, const char *text, int max_version) {
  static QrCode *to;
  to = &code, code = {};
  if (!*text) return;
  esp_qrcode_config_t how = {};
  how.max_qrcode_version = max_version, how.qrcode_ecc_level = ESP_QRCODE_ECC_LOW;
  how.display_func = [](esp_qrcode_handle_t made) {
    const int n = esp_qrcode_get_size(made);
    if (n > QR_MAX) return;
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) to->rows[y] |= (uint64_t)esp_qrcode_get_module(made, x, y) << x;
    to->n = (uint8_t)n;
  };
  esp_qrcode_generate(&how, text);
}
