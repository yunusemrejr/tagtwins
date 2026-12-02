/* tagtwins learning API. Credit: Yunus Emre Vurgun & Fable 5.2. MIT. */
#ifndef TAGTWINS_ML_H
#define TAGTWINS_ML_H
#include <stddef.h>
#include <stdint.h>
#include "../core/tagtwins_core.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Defaults: 200 common samples, 1 second/sample, 60 seconds maximum lag.
 * SIZE_MAX selects floor(60 / sample_period_seconds); otherwise max_lag is
 * an explicit number of samples. sample_period_seconds must be positive. */
typedef struct { size_t min_samples; size_t max_lag; double sample_period_seconds; } tw_options;
typedef struct { size_t first, second; int status, verdict; tw_evidence evidence; double slope, intercept; int conversion; } tw_result;
/* Samples are signal-major, all signals have n_samples regularly spaced values.
 * lag is in samples; y[t] is compared to x[t-lag]. Nonfinite values are missing.
 * The caller owns all arrays. Results are ordered by first, then second.
 * On capacity error, *count is the required number; no partial output is valid. */
void tw_options_default(tw_options *options);
int tw_compare(const double *x, const double *y, size_t n_samples, const tw_options *options, tw_result *result);
int tw_search(const double *signals, size_t n_signals, size_t n_samples, const tw_options *options, tw_result *results, size_t capacity, size_t *count);
/* Group indices and suggested originals, one entry per signal. */
int tw_groups(const double *signals, size_t n_signals, size_t n_samples, const tw_result *results, size_t count, size_t *group, size_t *original);
#ifdef __cplusplus
}
#endif
#endif
