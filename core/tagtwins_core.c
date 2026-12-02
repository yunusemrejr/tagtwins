/* tagtwins core: see tagtwins_core.h. Credit: Yunus Emre Vurgun & Fable 5.2. MIT. */
#include "tagtwins_core.h"

#include <math.h>
#include <string.h>

const char *tw_status_string(int status)
{
    switch (status) {
    case TW_OK: return "ok";
    case TW_ERR_NULL: return "a required pointer was NULL";
    case TW_ERR_ARG: return "a parameter is out of range";
    case TW_ERR_NODATA: return "too few usable samples";
    case TW_ERR_DEGEN: return "the signal is constant, the statistic is undefined";
    case TW_ERR_CAPACITY: return "the result buffer is too small";
    case TW_ERR_MEMORY: return "working memory could not be obtained";
    case TW_ERR_INTERNAL: return "unexpected internal failure";
    case TW_ERR_COMMON: return "not enough common data";
    default: return "unknown status";
    }
}

const char *tw_verdict_label(int verdict)
{
    switch (verdict) {
    case TW_VERDICT_SAME_SOURCE: return "same source";
    case TW_VERDICT_RESCALED: return "same source, rescaled";
    case TW_VERDICT_DELAYED: return "same source, delayed";
    case TW_VERDICT_RELATED: return "related, separate sensors";
    default: return "no relation";
    }
}

void tw_thresholds_default(tw_thresholds *t)
{
    if (t == NULL) return;
    t->rescaled_noise_r = 0.98;
    t->delayed_noise_r = 0.95;
    t->related_level_r = 0.90;
    t->related_noise_r = 0.50;
    t->weak_zero_fraction = 0.70;
}

static int is_finite(double v) { return isfinite(v) ? 1 : 0; }

void tw_pair_init(tw_pair *p)
{
    if (p == NULL) return;
    memset(p, 0, sizeof *p);
}

int tw_pair_push(tw_pair *p, double x, double y)
{
    double dx, dy;
    if (p == NULL) return TW_ERR_NULL;
    if (!is_finite(x) || !is_finite(y)) {
        p->n_missing += 1;
        p->have_prev = 0;
        return TW_OK;
    }
    p->n += 1;
    if (x == y) p->n_equal += 1;
    dx = x - p->mx;
    p->mx += dx / (double)p->n;
    dy = y - p->my;
    p->my += dy / (double)p->n;
    p->sxx += dx * (x - p->mx);
    p->syy += dy * (y - p->my);
    p->sxy += dx * (y - p->my);

    if (p->have_prev) {
        double sx = x - p->prev_x, sy = y - p->prev_y;
        if (is_finite(sx) && is_finite(sy)) {
            p->nd += 1;
            if (sx == 0.0) p->nd_zero_x += 1;
            if (sy == 0.0) p->nd_zero_y += 1;
            dx = sx - p->dmx;
            p->dmx += dx / (double)p->nd;
            dy = sy - p->dmy;
            p->dmy += dy / (double)p->nd;
            p->dxx += dx * (sx - p->dmx);
            p->dyy += dy * (sy - p->dmy);
            p->dxy += dx * (sy - p->dmy);
        }
    }
    p->prev_x = x;
    p->prev_y = y;
    p->have_prev = 1;
    return TW_OK;
}

static int correlation(uint64_t n, double sxx, double syy, double sxy, double *out)
{
    double r;
    if (out == NULL) return TW_ERR_NULL;
    if (n < 2) return TW_ERR_NODATA;
    if (!(sxx > 0.0) || !(syy > 0.0) || !is_finite(sxx) ||
        !is_finite(syy) || !is_finite(sxy)) return TW_ERR_DEGEN;
    r = (sxy / sqrt(sxx)) / sqrt(syy);
    if (!is_finite(r)) return TW_ERR_DEGEN;
    if (r > 1.0) r = 1.0;
    if (r < -1.0) r = -1.0;
    *out = r;
    return TW_OK;
}

int tw_pair_r_level(const tw_pair *p, double *out)
{
    if (p == NULL) return TW_ERR_NULL;
    return correlation(p->n, p->sxx, p->syy, p->sxy, out);
}

int tw_pair_r_noise(const tw_pair *p, double *out)
{
    if (p == NULL) return TW_ERR_NULL;
    return correlation(p->nd, p->dxx, p->dyy, p->dxy, out);
}

int tw_pair_line(const tw_pair *p, double *slope, double *intercept)
{
    double a;
    if (p == NULL || slope == NULL || intercept == NULL) return TW_ERR_NULL;
    if (p->n < 2) return TW_ERR_NODATA;
    if (!(p->sxx > 0.0)) return TW_ERR_DEGEN;
    a = p->sxy / p->sxx;
    *slope = a;
    *intercept = p->my - a * p->mx;
    return TW_OK;
}

int tw_pair_zero_fraction(const tw_pair *p, double *zero_x, double *zero_y)
{
    if (p == NULL || zero_x == NULL || zero_y == NULL) return TW_ERR_NULL;
    if (p->nd == 0) return TW_ERR_NODATA;
    *zero_x = (double)p->nd_zero_x / (double)p->nd;
    *zero_y = (double)p->nd_zero_y / (double)p->nd;
    return TW_OK;
}

void tw_pair_evidence(const tw_pair *p, int32_t lag, const tw_thresholds *t,
                      tw_evidence *out)
{
    double zx, zy;
    if (p == NULL || t == NULL || out == NULL) return;
    out->n_pairs = (int64_t)p->n;
    out->n_equal = (int64_t)p->n_equal;
    out->lag = lag;
    if (tw_pair_r_level(p, &out->r_level) != TW_OK) out->r_level = NAN;
    if (tw_pair_r_noise(p, &out->r_noise) != TW_OK) out->r_noise = NAN;
    if (tw_pair_zero_fraction(p, &zx, &zy) == TW_OK)
        out->noise_weak = (zx > t->weak_zero_fraction || zy > t->weak_zero_fraction) ? 1 : 0;
    else
        out->noise_weak = 1;
}

int tw_classify(const tw_evidence *e, const tw_thresholds *t, uint64_t min_pairs)
{
    double rn;
    if (e == NULL || t == NULL) return TW_VERDICT_NONE;
    if (e->n_pairs < 0 || (uint64_t)e->n_pairs < min_pairs || e->n_pairs < 2) return TW_VERDICT_NONE;
    /* Identical values count only when they vary: two equal constants say nothing. */
    if (e->lag == 0 && e->n_equal == e->n_pairs && is_finite(e->r_level))
        return TW_VERDICT_SAME_SOURCE;
    if (e->noise_weak || !is_finite(e->r_noise)) return TW_VERDICT_NONE;
    rn = fabs(e->r_noise);
    if (e->lag == 0 && rn >= t->rescaled_noise_r) return TW_VERDICT_RESCALED;
    if (e->lag != 0 && rn >= t->delayed_noise_r) return TW_VERDICT_DELAYED;
    if (e->lag == 0 && is_finite(e->r_level) && fabs(e->r_level) >= t->related_level_r &&
        rn < t->related_noise_r)
        return TW_VERDICT_RELATED;
    return TW_VERDICT_NONE;
}

/* ---- named conversions ------------------------------------------------------ */

typedef struct {
    int id;
    double slope;
    double intercept;
    const char *label;
} conversion_row;

static const conversion_row conversions[] = {
    {TW_CONV_IDENTITY, 1.0, 0.0, "x 1 (same units)"},
    {TW_CONV_NEGATE, -1.0, 0.0, "x -1 (sign flip)"},
    {TW_CONV_X0_001, 0.001, 0.0, "x 0.001"},
    {TW_CONV_X0_01, 0.01, 0.0, "x 0.01 (percent to fraction)"},
    {TW_CONV_X0_1, 0.1, 0.0, "x 0.1"},
    {TW_CONV_X10, 10.0, 0.0, "x 10"},
    {TW_CONV_X100, 100.0, 0.0, "x 100 (fraction to percent)"},
    {TW_CONV_X1000, 1000.0, 0.0, "x 1000"},
    {TW_CONV_C_TO_F, 1.8, 32.0, "x 1.8 + 32 (Celsius to Fahrenheit)"},
    {TW_CONV_F_TO_C, 5.0 / 9.0, -160.0 / 9.0, "x 5/9 - 17.78 (Fahrenheit to Celsius)"},
    {TW_CONV_C_TO_K, 1.0, 273.15, "x 1 + 273.15 (Celsius to Kelvin)"},
    {TW_CONV_K_TO_C, 1.0, -273.15, "x 1 - 273.15 (Kelvin to Celsius)"},
    {TW_CONV_BAR_TO_PSI, 14.5038, 0.0, "x 14.5038 (bar to psi)"},
    {TW_CONV_PSI_TO_BAR, 0.0689476, 0.0, "x 0.0689476 (psi to bar)"},
};

int tw_name_conversion(double slope, double intercept, double y_spread)
{
    size_t i;
    if (!is_finite(slope) || !is_finite(intercept)) return TW_CONV_NONE;
    if (!is_finite(y_spread) || y_spread < 0.0) y_spread = 0.0;
    for (i = 0; i < sizeof conversions / sizeof conversions[0]; ++i) {
        const conversion_row *c = &conversions[i];
        double scale = fabs(c->intercept) > y_spread ? fabs(c->intercept) : y_spread;
        if (fabs(slope - c->slope) <= 0.01 * fabs(c->slope) &&
            fabs(intercept - c->intercept) <= 0.01 * scale)
            return c->id;
    }
    return TW_CONV_NONE;
}

const char *tw_conversion_label(int conversion)
{
    size_t i;
    for (i = 0; i < sizeof conversions / sizeof conversions[0]; ++i)
        if (conversions[i].id == conversion) return conversions[i].label;
    return "no known conversion";
}

/* ---- identity hash ------------------------------------------------------------ */

uint64_t tw_hash_series(const double *x, size_t n)
{
    uint64_t h = 1469598103934665603ULL; /* FNV-1a offset basis */
    size_t i;
    int b;
    if (x == NULL) return h;
    for (i = 0; i < n; ++i) {
        uint64_t bits;
        double v = x[i];
        if (!is_finite(v)) bits = 0x7ff8000000000001ULL;
        else if (v == 0.0) bits = 0;
        else memcpy(&bits, &v, sizeof bits);
        for (b = 0; b < 8; ++b) {
            h ^= (bits >> (8 * b)) & 0xffu;
            h *= 1099511628211ULL; /* FNV prime */
        }
    }
    return h;
}
