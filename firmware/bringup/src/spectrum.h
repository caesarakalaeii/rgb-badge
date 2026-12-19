// Spectrum of the microphone for the bring-up probe: octave band levels and
// the strongest frequency, from 64 ms windows at 16 kHz. No Arduino
// dependency: test/test_pd.cpp runs on the host.
#pragma once
#include <math.h>

const int SPEC_N = 1024;        // samples per window, a power of two
const float SPEC_HZ = 16000;    // sample rate: one bin is 15.6 Hz
const int SPEC_BANDS = 9;       // octaves centred on 31.5 Hz ... 8 kHz
const char *const SPEC_LABEL[SPEC_BANDS] = {"31", "63", "125", "250", "500", "1k", "2k", "4k", "8k"};
// Lower edge of the first band. Each band ends at twice its lower edge; the
// last one is cut short at half the sample rate.
const float SPEC_FIRST_HZ = 22.1;

// In-place radix-2 FFT of n complex values, n a power of two.
inline void fft(float *re, float *im, int n) {
  for (int i = 1, j = 0; i < n; i++) {  // bit-reversed order
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float t = re[i]; re[i] = re[j]; re[j] = t;
      t = im[i]; im[i] = im[j]; im[j] = t;
    }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float wr = cosf(-2 * M_PI / len), wi = sinf(-2 * M_PI / len);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = i; k < i + len / 2; k++) {
        float vr = re[k + len / 2] * cr - im[k + len / 2] * ci, vi = re[k + len / 2] * ci + im[k + len / 2] * cr;
        re[k + len / 2] = re[k] - vr; im[k + len / 2] = im[k] - vi;
        re[k] += vr; im[k] += vi;
        float t = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = t;
      }
    }
  }
}

// Adds the power spectrum of one window to acc: mean-square per bin, one
// side, after a Hann window, scaled so that the bins of a signal add up to
// its mean-square whatever its frequency. x is used as scratch space.
inline void spectrum_add(float x[SPEC_N], float acc[SPEC_N / 2 + 1]) {
  static float im[SPEC_N];
  double window_power = 0;
  for (int i = 0; i < SPEC_N; i++) {
    float w = 0.5f - 0.5f * cosf(2 * M_PI * i / SPEC_N);
    x[i] *= w;
    im[i] = 0;
    window_power += w * w;
  }
  fft(x, im, SPEC_N);
  for (int k = 0; k <= SPEC_N / 2; k++) {
    float both_sides = k == 0 || k == SPEC_N / 2 ? 1 : 2;
    acc[k] += both_sides * (x[k] * x[k] + im[k] * im[k]) / (SPEC_N * window_power);
  }
}

// Mean-square per octave band from the sum of `windows` spectra. What lies
// below the first band (DC, rumble under 22 Hz) is left out.
inline void spectrum_bands(const float acc[SPEC_N / 2 + 1], int windows, double band[SPEC_BANDS]) {
  for (int b = 0; b < SPEC_BANDS; b++) band[b] = 0;
  for (int k = 0; k <= SPEC_N / 2; k++) {
    float hz = k * SPEC_HZ / SPEC_N;
    if (hz < SPEC_FIRST_HZ) continue;
    int b = (int)log2f(hz / SPEC_FIRST_HZ);
    band[b < SPEC_BANDS ? b : SPEC_BANDS - 1] += acc[k] / windows;
  }
}

// Frequency of the strongest bin above the first band's lower edge.
inline float spectrum_peak_hz(const float acc[SPEC_N / 2 + 1]) {
  int peak = SPEC_N / 2;
  for (int k = SPEC_N / 2; k * SPEC_HZ / SPEC_N >= SPEC_FIRST_HZ; k--)
    if (acc[k] > acc[peak]) peak = k;
  return peak * SPEC_HZ / SPEC_N;
}
