// Which of the known Wi-Fi networks to join (docs/adr/0011), and the address to have there. No Arduino
// dependency, so test/test_pd.cpp runs it on the PC.
#pragma once
#include <stdint.h>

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

// The address a badge takes in the network it got the address `ip` in, always the same one there: a number of
// its own (from `seed`) in the upper half, as hotspots give out theirs from the bottom. Never the gateway's
// nor the broadcast address. A network of fewer than eight addresses leaves it with `ip`. In host byte order.
inline uint32_t wifi_pin(uint32_t ip, uint32_t gateway, uint32_t mask, uint32_t seed) {
  if (!mask || ~mask < 7) return ip;
  const uint32_t half = (~mask >> 1) + 1, net = ip & mask, pin = net | (half + seed % (half - 1));
  return pin != gateway ? pin : net | (half + (seed + 1) % (half - 1));
}
