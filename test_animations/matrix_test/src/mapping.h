// Geometry of the matrix board, checked against the PCB by ../test_mapping.py.
#pragma once
#include <cstdint>

constexpr int WIDTH = 40;
constexpr int HEIGHT = 64;
constexpr int CHAINS = 8;  // DA..DH, driven by DATA1..DATA8
constexpr int CHAIN_LEN = 320;
constexpr int NUM_LEDS = CHAINS * CHAIN_LEN;

// Index of pixel (x, y), seen from the front with (0, 0) top left, into one
// array that holds the 8 chains back to back. Each chain covers 8 rows and
// snakes: left to right on even rows, right to left on odd ones.
constexpr int ledIndex(int x, int y) {
  return y * WIDTH + (y % 2 ? WIDTH - 1 - x : x);
}

// Pixel (x, y) of a 1-bit frame as ffmpeg's monob writes it: row by row from
// the top left, leftmost pixel in the top bit, rows padded to whole bytes.
constexpr bool framePixel(const uint8_t *frame, int x, int y) {
  return frame[y * ((WIDTH + 7) / 8) + x / 8] >> (7 - x % 8) & 1;
}
