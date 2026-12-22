// Which of the known Wi-Fi networks to join (docs/adr/0011). No Arduino
// dependency, so test/test_pd.cpp runs it on the PC.
#pragma once

struct WifiNetwork {
  const char *ssid, *pass;
};

// The index into known (k of them) of the strongest known network among a
// scan's n results, -1 if the scan found none. ssid(i) and rssi(i) give the
// scan's i-th network; ssid(i) compares with == to a C string.
template <class Ssid, class Rssi>
inline int wifi_pick(const WifiNetwork *known, int k, int n, Ssid ssid, Rssi rssi) {
  int best = -1, best_rssi = 0;
  for (int i = 0; i < n; i++)
    for (int j = 0; j < k; j++)
      if (ssid(i) == known[j].ssid && (best < 0 || rssi(i) > best_rssi)) best = j, best_rssi = rssi(i);
  return best;
}
