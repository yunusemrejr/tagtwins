/*
 * tagtwins core: the per-pair comparison a gateway could run.
 *
 * Plain C99, no allocation, no global state. Two tags are compared one sample
 * pair at a time: the running statistics live in a caller-owned tw_pair and
 * are turned into a verdict by tw_classify. Nothing here knows about files,
 * names or clocks.
 *
 * Status codes are ints; 0 (TW_OK) means the output is valid. Missing data:
 * NaN and +-Inf count as missing and are skipped; a missing sample also
 * breaks the chain of first differences (no difference is formed across a gap).
 *
 * Credit: Yunus Emre Vurgun & Fable 5.2. Licence MIT.
 */
#ifndef TAGTWINS_CORE_H
#define TAGTWINS_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- status codes (the first five match plantbench's plb_ codes) --------- */
#define TW_OK 0
#define TW_ERR_NULL (-1)     /* required pointer was NULL                    */
#define TW_ERR_ARG (-2)      /* bad parameter                                */
#define TW_ERR_NODATA (-3)   /* too few usable samples for the statistic     */
#define TW_ERR_DEGEN (-4)    /* statistic undefined: a constant signal       */
#define TW_ERR_CAPACITY (-6) /* caller's result buffer is too small          */
#define TW_ERR_MEMORY (-7)   /* working memory could not be obtained         */
#define TW_ERR_INTERNAL (-8) /* unexpected failure inside the library        */
#define TW_ERR_COMMON (-9)   /* not enough common data                       */

/* Human-readable status text. Static storage. */
const char *tw_status_string(int status);

/* ---- verdicts ------------------------------------------------------------ */
#define TW_VERDICT_NONE 0
#define TW_VERDICT_SAME_SOURCE 1 /* identical values                         */
#define TW_VERDICT_RESCALED 2    /* same noise, different units (y = a x + b) */
#define TW_VERDICT_DELAYED 3     /* same noise, shifted in time              */
#define TW_VERDICT_RELATED 4     /* same trend, independent noise            */

/* Plain wording of a verdict. Static storage. */
const char *tw_verdict_label(int verdict);

/* The decision thresholds. tw_thresholds_default fills the documented values. */
typedef struct {
    double rescaled_noise_r;   /* 0.98: |r_noise| at lag 0 for "rescaled"      */
    double delayed_noise_r;    /* 0.95: |r_noise| at a lag for "delayed"       */
    double related_level_r;    /* 0.90: |r_level| for "related"                */
    double related_noise_r;    /* 0.50: |r_noise| must stay below this         */
    double weak_zero_fraction; /* 0.70: share of zero differences = no noise   */
} tw_thresholds;

void tw_thresholds_default(tw_thresholds *t);

/* ---- streaming pair statistics ------------------------------------------- */

/* Running statistics of two inputs. Fields are public only so the struct can
 * live on the caller's stack or in an array; read results through the
 * functions below. */
typedef struct {
    uint64_t n;         /* sample pairs with both values finite              */
    uint64_t n_equal;   /* of those, pairs with x == y exactly               */
    uint64_t n_missing; /* sample pairs with a missing value                 */
    double mx, my, sxx, syy, sxy; /* Welford means and co-moments of levels  */
    uint64_t nd;        /* difference pairs (both series stepped)            */
    uint64_t nd_zero_x; /* of those, steps where x did not change            */
    uint64_t nd_zero_y;
    double dmx, dmy, dxx, dyy, dxy; /* the same for first differences        */
    double prev_x, prev_y;
    int have_prev;
} tw_pair;

void tw_pair_init(tw_pair *p);

/* Add one sample pair. Missing values are counted and skipped. */
int tw_pair_push(tw_pair *p, double x, double y);

/* Pearson correlation of the levels. TW_ERR_NODATA below 2 pairs,
 * TW_ERR_DEGEN when x or y is constant. Clamped to [-1, 1]. */
int tw_pair_r_level(const tw_pair *p, double *out);

/* Pearson correlation of the first differences (the noise-dominated part).
 * Same conditions as tw_pair_r_level, counted over difference pairs. */
int tw_pair_r_noise(const tw_pair *p, double *out);

/* Least-squares line y = slope x + intercept through the levels (not robust;
 * the robust fit is in tagtwins_ml). TW_ERR_DEGEN when x is constant. */
int tw_pair_line(const tw_pair *p, double *slope, double *intercept);

/* Share of difference steps in which a series did not change, 0..1.
 * TW_ERR_NODATA when no difference pair exists. */
int tw_pair_zero_fraction(const tw_pair *p, double *zero_x, double *zero_y);

/* ---- verdict --------------------------------------------------------------- */

/* The evidence for one pair at one lag. NaN marks an undefined correlation. */
typedef struct {
    int64_t n_pairs;  /* finite sample pairs compared                         */
    int64_t n_equal;  /* of those, identical values                           */
    double r_level;
    double r_noise;
    int32_t lag;      /* samples; y[t] is compared with x[t - lag]            */
    int32_t noise_weak; /* 1 when either series has almost no noise           */
} tw_evidence;

/* Fill the evidence from a pair accumulated at the given lag. */
void tw_pair_evidence(const tw_pair *p, int32_t lag, const tw_thresholds *t,
                      tw_evidence *out);

/* Apply the rules: identical values -> same source; weak noise -> nothing
 * else is claimed; lag 0 and |r_noise| >= rescaled_noise_r -> rescaled; lag
 * != 0 and |r_noise| >= delayed_noise_r -> delayed; |r_level| >=
 * related_level_r with |r_noise| < related_noise_r -> related; otherwise none.
 * Fewer than min_pairs compared pairs gives none. */
int tw_classify(const tw_evidence *e, const tw_thresholds *t, uint64_t min_pairs);

/* ---- named conversions ----------------------------------------------------- */
#define TW_CONV_NONE 0
#define TW_CONV_IDENTITY 1
#define TW_CONV_NEGATE 2
#define TW_CONV_X0_001 3
#define TW_CONV_X0_01 4
#define TW_CONV_X0_1 5
#define TW_CONV_X10 6
#define TW_CONV_X100 7
#define TW_CONV_X1000 8
#define TW_CONV_C_TO_F 9
#define TW_CONV_F_TO_C 10
#define TW_CONV_C_TO_K 11
#define TW_CONV_K_TO_C 12
#define TW_CONV_BAR_TO_PSI 13
#define TW_CONV_PSI_TO_BAR 14

/* The known conversion that y = slope x + intercept matches within 1 % (slope
 * relative to the nominal one; intercept relative to the larger of the
 * nominal intercept and y_spread, the standard deviation of y), or
 * TW_CONV_NONE. */
int tw_name_conversion(double slope, double intercept, double y_spread);

/* Wording of a conversion, e.g. "x 1.8 + 32 (Celsius to Fahrenheit)". */
const char *tw_conversion_label(int conversion);

/* ---- identity hash ----------------------------------------------------------- */

/* 64-bit FNV-1a hash of the values: -0.0 equals 0.0 and every missing value
 * hashes alike, so two series that match where present and are missing at the
 * same places hash equal. Equal hash must be verified by comparison. */
uint64_t tw_hash_series(const double *x, size_t n);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* TAGTWINS_CORE_H */
