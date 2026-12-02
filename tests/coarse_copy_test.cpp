#include "../ml/tagtwins_ml.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

int main() {
    constexpr size_t n = 1000;
    std::vector<double> source(n), quantised(n), deadbanded(n);
    for (size_t i = 0; i < n; ++i)
        source[i] = std::sin(static_cast<double>(i) * 0.02) + 0.03 * std::sin(static_cast<double>(i) * 1.7);
    const auto limits = std::minmax_element(source.begin(), source.end());
    const double low = *limits.first, span = *limits.second - low;
    double held = source[0];
    for (size_t i = 0; i < n; ++i) {
        quantised[i] = low + std::round((source[i] - low) * 7.0 / span) * span / 7.0;
        if (std::fabs(source[i] - held) > 0.1 * span) held = source[i];
        deadbanded[i] = held;
    }
    tw_options options; tw_options_default(&options); options.max_lag = 5;
    tw_result quant{}, dead{};
    assert(tw_compare(source.data(), quantised.data(), n, &options, &quant) == TW_OK);
    assert(tw_compare(source.data(), deadbanded.data(), n, &options, &dead) == TW_OK);
    std::printf("8-level copy: verdict %d, weak noise %d; 10%% deadband copy: verdict %d, weak noise %d\n", quant.verdict, quant.evidence.noise_weak, dead.verdict, dead.evidence.noise_weak);
    assert(quant.verdict == TW_VERDICT_NONE && quant.evidence.noise_weak);
    assert(dead.verdict == TW_VERDICT_NONE && dead.evidence.noise_weak);
}
