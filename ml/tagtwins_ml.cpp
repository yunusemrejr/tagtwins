/* tagtwins learning kernel. Credit: Yunus Emre Vurgun & Fable 5.2. MIT. */
#include "tagtwins_ml.h"
#include "plb_stats.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <vector>

namespace {
constexpr size_t fit_limit = 256;
int normalize(tw_options *o, size_t n) {
    if (!std::isfinite(o->sample_period_seconds) || o->sample_period_seconds <= 0.0) return TW_ERR_ARG;
    if (o->max_lag == SIZE_MAX) {
        double lags = std::floor(60.0 / o->sample_period_seconds);
        if (!std::isfinite(lags) || lags > static_cast<double>(INT32_MAX)) return TW_ERR_ARG;
        o->max_lag = static_cast<size_t>(lags);
        if (n && o->max_lag >= n) o->max_lag = n - 1;
    }
    return TW_OK;
}
int check(size_t n, const tw_options *o) {
    if (!o) return TW_ERR_NULL;
    if (o->min_samples < 2 || o->max_lag >= n || o->max_lag > static_cast<size_t>(INT32_MAX)) return TW_ERR_ARG;
    if (n < o->min_samples) return TW_ERR_NODATA;
    return TW_OK;
}
int pair_at(const double *x, const double *y, size_t n, int32_t lag, const tw_options *o, tw_pair *pair, tw_evidence *e) {
    const size_t shift = static_cast<size_t>(lag < 0 ? -static_cast<int64_t>(lag) : lag);
    const size_t overlap = n - shift;
    tw_pair_init(pair);
    for (size_t i = 0; i < overlap; ++i) {
        const size_t xi = i + (lag < 0 ? shift : 0);
        const size_t yi = i + (lag > 0 ? shift : 0);
        tw_pair_push(pair, x[xi], y[yi]);
    }
    if (pair->n < o->min_samples || pair->n < (overlap / 2 + overlap % 2)) return TW_ERR_COMMON;
    tw_thresholds t; tw_thresholds_default(&t);
    tw_pair_evidence(pair, lag, &t, e);
    return TW_OK;
}
int compare_impl(const double *x, const double *y, size_t n, const tw_options *o, tw_result *out) {
    tw_pair base; tw_evidence ev; tw_thresholds thresholds; tw_thresholds_default(&thresholds);
    int st = pair_at(x, y, n, 0, o, &base, &ev);
    if (st != TW_OK) return st;
    if (!std::isfinite(ev.r_level)) return TW_ERR_DEGEN;
    tw_result r{}; r.evidence = ev; r.verdict = tw_classify(&ev, &thresholds, o->min_samples);
    tw_pair best_pair = base;
    if (r.verdict != TW_VERDICT_SAME_SOURCE && r.verdict != TW_VERDICT_RESCALED && !ev.noise_weak) {
        double best = std::isfinite(ev.r_noise) ? std::fabs(ev.r_noise) : 0.0;
        for (size_t d = 1; d <= o->max_lag; ++d) {
            for (int sign : {-1, 1}) {
                tw_pair p; tw_evidence e;
                if (pair_at(x, y, n, static_cast<int32_t>(sign * static_cast<int64_t>(d)), o, &p, &e) != TW_OK || e.noise_weak || !std::isfinite(e.r_noise)) continue;
                if (std::fabs(e.r_noise) > best) { best = std::fabs(e.r_noise); best_pair = p; r.evidence = e; }
            }
        }
        if (r.evidence.lag != 0 && best >= thresholds.delayed_noise_r) r.verdict = TW_VERDICT_DELAYED;
        else { r.evidence = ev; best_pair = base; }
    }
    r.slope = std::numeric_limits<double>::quiet_NaN(); r.intercept = r.slope;
    if (r.verdict == TW_VERDICT_SAME_SOURCE || r.verdict == TW_VERDICT_RESCALED || r.verdict == TW_VERDICT_DELAYED) {
        std::vector<double> a, b;
        size_t lag = static_cast<size_t>(std::abs(static_cast<int64_t>(r.evidence.lag)));
        size_t overlap = n - lag;
        size_t stride = std::max<size_t>(1, (overlap + fit_limit - 1) / fit_limit);
        for (size_t i = 0; i < overlap; i += stride) {
            double xx = x[i + (r.evidence.lag < 0 ? lag : 0)];
            double yy = y[i + (r.evidence.lag > 0 ? lag : 0)];
            if (std::isfinite(xx) && std::isfinite(yy)) { a.push_back(xx); b.push_back(yy); }
        }
        size_t scratch_n = plb_theil_sen_scratch(a.size());
        if (scratch_n == SIZE_MAX) return TW_ERR_ARG;
        std::vector<double> scratch(scratch_n); plb_senfit fit;
        if (plb_theil_sen(a.data(), b.data(), a.size(), &fit, scratch.data(), scratch.size()) == PLB_OK) {
            r.slope = fit.slope; r.intercept = fit.intercept;
            double spread = best_pair.n > 1 ? std::sqrt(best_pair.syy / static_cast<double>(best_pair.n)) : 0.0;
            r.conversion = tw_name_conversion(r.slope, r.intercept, spread);
        }
    }
    *out = r; return TW_OK;
}
}
extern "C" void tw_options_default(tw_options *o) { if (o) { o->min_samples = 200; o->max_lag = SIZE_MAX; o->sample_period_seconds = 1.0; } }
extern "C" int tw_compare(const double *x, const double *y, size_t n, const tw_options *o, tw_result *out) {
    if (!x || !y || !out || !o) return TW_ERR_NULL;
    tw_options local = *o; int st = normalize(&local, n); if (st != TW_OK) return st;
    o = &local; st = check(n, o); if (st != TW_OK) return st;
    try { return compare_impl(x, y, n, o, out); } catch (const std::bad_alloc &) { return TW_ERR_MEMORY; } catch (...) { return TW_ERR_INTERNAL; }
}
extern "C" int tw_search(const double *s, size_t count, size_t n, const tw_options *o, tw_result *out, size_t capacity, size_t *used) {
    if (!s || !o || !used || (capacity && !out)) return TW_ERR_NULL;
    *used = 0;
    if (count < 2 || (n && count > SIZE_MAX / n)) return TW_ERR_ARG;
    tw_options local = *o; int st = normalize(&local, n); if (st != TW_OK) return st;
    o = &local; st = check(n, o); if (st != TW_OK) return st;
    try {
        size_t block = o->max_lag ? 2 * o->max_lag : 1;
        size_t blocks = n / block + (n % block != 0);
        if (blocks && count > SIZE_MAX / blocks) return TW_ERR_ARG;
        std::vector<double> coarse(count * blocks, std::numeric_limits<double>::quiet_NaN());
        if (count > 400) for (size_t k = 0; k < count; ++k) for (size_t b = 0; b < blocks; ++b) {
            double mean = 0; size_t valid = 0;
            for (size_t i = b * block; i < std::min(n, (b + 1) * block); ++i) if (std::isfinite(s[k*n+i])) { ++valid; mean += (s[k*n+i] - mean) / static_cast<double>(valid); }
            if (valid) coarse[k*blocks+b] = mean;
        }
        std::vector<unsigned char> missing(count, 0);
        for (size_t i = 0; i < count; ++i)
            for (size_t k = 0; k < n; ++k) if (!std::isfinite(s[i*n+k])) { missing[i] = 1; break; }
        size_t needed = 0;
        for (size_t i = 0; i < count; ++i) for (size_t j = i+1; j < count; ++j) {
            if (missing[i] || missing[j]) {
                size_t common = 0;
                for (size_t k = 0; k < n; ++k) if (std::isfinite(s[i*n+k]) && std::isfinite(s[j*n+k])) ++common;
                if (common < o->min_samples || common < n/2 + n%2) {
                    tw_result result{}; result.first = i; result.second = j; result.status = TW_ERR_COMMON;
                    if (needed < capacity) out[needed] = result;
                    ++needed; continue;
                }
            }
            if (count > 400) {
                double r;
                if (plb_pearson(&coarse[i*blocks], &coarse[j*blocks], blocks, &r) != PLB_OK || std::fabs(r) < 0.8) continue;
            }
            tw_result result{}; st = compare_impl(s+i*n, s+j*n, n, o, &result);
            if (st == TW_ERR_COMMON || st == TW_ERR_DEGEN) continue;
            if (st != TW_OK) return st;
            if (result.verdict == TW_VERDICT_NONE) continue;
            result.first = i; result.second = j;
            if (needed < capacity) out[needed] = result;
            ++needed;
        }
        *used = needed; return needed > capacity ? TW_ERR_CAPACITY : TW_OK;
    } catch (const std::bad_alloc &) { return TW_ERR_MEMORY; } catch (...) { return TW_ERR_INTERNAL; }
}
extern "C" int tw_groups(const double *s, size_t ns, size_t n, const tw_result *results, size_t count, size_t *group, size_t *original) {
    if (!s || !group || !original || (count && !results)) return TW_ERR_NULL;
    if (!ns || !n || ns > SIZE_MAX / n) return TW_ERR_ARG;
    try {
        std::vector<size_t> parent(ns), delayed(ns, 0), best(ns);
        std::vector<double> resolution(ns, std::numeric_limits<double>::infinity());
        for (size_t i = 0; i < ns; ++i) parent[i] = i;
        for (size_t i = 0; i < count; ++i) {
            const tw_result &r = results[i];
            if (r.first >= ns || r.second >= ns) return TW_ERR_ARG;
            if (r.status != TW_OK || r.verdict < TW_VERDICT_SAME_SOURCE || r.verdict > TW_VERDICT_DELAYED) continue;
            size_t a = r.first, b = r.second;
            while (parent[a] != a) a = parent[a];
            while (parent[b] != b) b = parent[b];
            if (a != b) parent[std::max(a,b)] = std::min(a,b);
            if (r.verdict == TW_VERDICT_DELAYED) {
                if (r.evidence.lag > 0) ++delayed[r.second];
                else if (r.evidence.lag < 0) ++delayed[r.first];
            }
        }
        for (size_t i = 0; i < ns; ++i) {
            size_t root = i; while (parent[root] != root) root = parent[root]; group[i] = root; best[i] = SIZE_MAX;
            double lo = std::numeric_limits<double>::infinity(), hi = -lo, step = lo;
            for (size_t j = 0; j < n; ++j) {
                double v = s[i*n+j]; if (!std::isfinite(v)) continue;
                lo = std::min(lo,v); hi = std::max(hi,v);
                if (j && std::isfinite(s[i*n+j-1])) { double d = std::fabs(v - s[i*n+j-1]); if (d > 0) step = std::min(step,d); }
            }
            if (hi > lo && std::isfinite(hi-lo)) resolution[i] = step / (hi-lo);
        }
        for (size_t i = 0; i < ns; ++i) {
            size_t &b = best[group[i]];
            if (b == SIZE_MAX || delayed[i] < delayed[b] || (delayed[i] == delayed[b] && resolution[i] < resolution[b])) b = i;
        }
        for (size_t i = 0; i < ns; ++i) original[i] = best[group[i]];
        return TW_OK;
    } catch (const std::bad_alloc &) { return TW_ERR_MEMORY; } catch (...) { return TW_ERR_INTERNAL; }
}
