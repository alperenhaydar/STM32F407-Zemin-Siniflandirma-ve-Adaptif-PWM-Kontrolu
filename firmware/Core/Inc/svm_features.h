#ifndef SVM_FEATURES_H
#define SVM_FEATURES_H

#include <stdint.h>

/* Trained feature definition: one Z-axis window (400 samples, 400 Hz).
 * Features in this exact order:
 * RMS g, Pearson kurtosis, Welch band powers 5-25 / 25-70 / 70-150 Hz,
 * high-to-low band ratio, spectral flatness 5-150 Hz.
 * Uses embedded 256-point radix-2 FFT; no CMSIS-DSP add-on needed. */
#define SVM_N_SAMPLES 400U
#define SVM_N_FEATURES 7U

void SVM_Features_Init(void); /* Call once at boot (precomputes Hann/FFT twiddles). */
/* Returns 0 on success, otherwise nonzero. */
int SVM_Features_FromRawZ(const int8_t raw_z[SVM_N_SAMPLES], float features[SVM_N_FEATURES]);

#endif
