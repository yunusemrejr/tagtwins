#include "../ml/tagtwins_ml.h"
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <limits>
#include <vector>

static uint64_t rng = 0x123456789abcdefULL;
static double random_value() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return static_cast<double>(rng >> 11) / 9007199254740992.0 - 0.5; }
static void planted_day() {
    constexpr size_t count = 300, n = 8640;
    std::vector<double> signals(count*n);
    for (double &v : signals) v = random_value();
    tw_options opt; tw_options_default(&opt); opt.sample_period_seconds = 10.0;
    size_t found[5]{};
    const size_t expected[5] = {8,8,8,6,6};
    size_t k = 0;
    for (size_t kind=0; kind<5; ++kind) for (size_t p=0; p<expected[kind]; ++p, ++k) {
        double *a = signals.data() + 2*k*n;
        double *b = a+n;
        for (size_t i=0; i<n; ++i) a[i] = 20.0 + 4.0*std::sin(i*0.003 + p*0.1) + 0.5*random_value();
        const int lag = 1 + static_cast<int>(p%6);
        double held = a[0];
        for (size_t i=0; i<n; ++i) {
            if (kind == 0) b[i] = a[i];
            else if (kind == 1) b[i] = (p%2 ? -1.8 : 1.8)*a[i] + 32.0;
            else if (kind == 2) b[i] = i>=static_cast<size_t>(lag) ? a[i-lag] : std::numeric_limits<double>::quiet_NaN();
            else if (kind == 3) b[i] = std::round(a[i]*100.0)/100.0;
            else { if (std::fabs(a[i]-held)>0.01) held=a[i]; b[i]=held; }
        }
        tw_result r{}; assert(tw_compare(a,b,n,&opt,&r)==TW_OK);
        int want = kind==0 ? TW_VERDICT_SAME_SOURCE : kind==2 ? TW_VERDICT_DELAYED : TW_VERDICT_RESCALED;
        bool ok = r.verdict==want;
        if (kind==2) ok = ok && r.evidence.lag==lag && std::fabs(r.slope-1.0)<0.001 && std::fabs(r.intercept)<0.01;
        if (kind==1) ok = ok && std::fabs(r.slope-(p%2 ? -1.8 : 1.8))<0.001 && std::fabs(r.intercept-32.0)<0.01;
        if (kind==0 || kind>=3) ok = ok && std::fabs(r.slope-1.0)<0.02 && std::fabs(r.intercept)<0.4;
        found[kind] += ok ? 1 : 0;
    }
    for (size_t i=0;i<5;++i) assert(found[i]==expected[i]);
    size_t wrong=0;
    for (size_t p=0;p<20;++p) {
        double *a=signals.data()+(72+2*p)*n, *b=a+n;
        for (size_t i=0;i<n;++i) {
            double t=20.0+4.0*std::sin(i*0.003+p*0.1);
            double amp=0.04+0.12*static_cast<double>(p%4)/3.0;
            a[i]=t+amp*(2.0*random_value()); b[i]=1.001*t+amp*(2.0*random_value());
        }
        tw_result r{}; assert(tw_compare(a,b,n,&opt,&r)==TW_OK);
        if (r.verdict>=TW_VERDICT_SAME_SOURCE && r.verdict<=TW_VERDICT_DELAYED) ++wrong;
    }
    assert(wrong==0);
    std::vector<tw_result> hits(count*(count-1)/2);
    size_t hit_count=0;
    assert(tw_search(signals.data(),count,n,&opt,hits.data(),hits.size(),&hit_count)==TW_OK);
    for (size_t p=0;p<36;++p) {
        bool present=false;
        for (size_t i=0;i<hit_count;++i) if (hits[i].first==2*p && hits[i].second==2*p+1 && hits[i].verdict>=TW_VERDICT_SAME_SOURCE && hits[i].verdict<=TW_VERDICT_DELAYED) present=true;
        assert(present);
    }
    for (size_t i=0;i<hit_count;++i) {
        if (hits[i].verdict>=TW_VERDICT_SAME_SOURCE && hits[i].verdict<=TW_VERDICT_DELAYED)
            assert(hits[i].first<72 && hits[i].first%2==0 && hits[i].second==hits[i].first+1);
    }
    std::printf("one day, 300 signals: exact %zu/8; rescaled %zu/8; delayed %zu/8; quantised %zu/6; deadband %zu/6\n",found[0],found[1],found[2],found[3],found[4]);
    std::printf("one day: honest neighbours wrongly reported %zu/20\n",wrong);
}
int main() {
    planted_day();
    constexpr size_t n = 320;
    std::vector<double> x(n), exact(n), scaled(n), delayed(n), sensor(n), quant(n), dead(n), other(n);
    for (size_t i=0;i<n;++i) {
        double trend = 20.0 + 4.0 * std::sin(static_cast<double>(i)*0.027);
        x[i] = trend + random_value()*0.5;
        exact[i] = x[i]; scaled[i] = 1.8*x[i]+32.0; sensor[i] = trend+random_value()*0.5;
        quant[i] = std::round(trend); dead[i] = std::floor(trend/2.0)*2.0; other[i] = random_value();
    }
    for (size_t i=0;i<n;++i) delayed[i] = i>=3 ? x[i-3] : std::numeric_limits<double>::quiet_NaN();
    tw_options opt; tw_options_default(&opt); opt.max_lag=5; tw_result result{};
    assert(tw_compare(x.data(),exact.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_SAME_SOURCE);
    assert(tw_compare(x.data(),scaled.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_RESCALED);
    assert(std::fabs(result.slope-1.8)<1e-8 && std::fabs(result.intercept-32.0)<1e-8 && result.conversion==TW_CONV_C_TO_F);
    assert(tw_compare(x.data(),delayed.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_DELAYED && result.evidence.lag==3);
    assert(tw_compare(x.data(),quant.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_NONE && result.evidence.noise_weak);
    assert(tw_compare(quant.data(),quant.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_SAME_SOURCE && result.evidence.noise_weak);
    assert(tw_compare(dead.data(),dead.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_SAME_SOURCE && result.evidence.noise_weak);
    assert(tw_compare(x.data(),sensor.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_RELATED);
    assert(tw_compare(x.data(),other.data(),n,&opt,&result)==TW_OK && result.verdict==TW_VERDICT_NONE);
    assert(tw_compare(x.data(),x.data(),0,&opt,&result)==TW_ERR_ARG);
    assert(tw_compare(x.data(),x.data(),1,&opt,&result)==TW_ERR_ARG);
    std::vector<double> constant(n,1.0), missing(n,std::numeric_limits<double>::infinity());
    assert(tw_compare(constant.data(),constant.data(),n,&opt,&result)==TW_ERR_DEGEN);
    assert(tw_compare(missing.data(),x.data(),n,&opt,&result)==TW_ERR_COMMON);
    missing[0]=std::numeric_limits<double>::quiet_NaN();
    assert(tw_compare(missing.data(),x.data(),n,&opt,&result)==TW_ERR_COMMON);
    std::vector<double> two; two.insert(two.end(),x.begin(),x.end()); two.insert(two.end(),scaled.begin(),scaled.end());
    tw_result pair[2]; size_t found=0;
    assert(tw_search(two.data(),2,n,&opt,pair,2,&found)==TW_OK && found==1 && pair[0].verdict==TW_VERDICT_RESCALED);
    tw_options defaults; tw_options_default(&defaults); defaults.sample_period_seconds = 10.0;
    assert(tw_compare(x.data(),delayed.data(),n,&defaults,&result)==TW_OK && result.verdict==TW_VERDICT_DELAYED && result.evidence.lag==3);
    std::vector<double> badtwo = two;
    for (size_t i=0;i<n;++i) badtwo[n+i] = std::numeric_limits<double>::quiet_NaN();
    assert(tw_search(badtwo.data(),2,n,&opt,pair,2,&found)==TW_OK && found==1 && pair[0].status==TW_ERR_COMMON && pair[0].verdict==TW_VERDICT_NONE);
    std::vector<double> three = two; three.insert(three.end(), delayed.begin(), delayed.end());
    tw_result edges[3]{};
    size_t edge_count=0;
    assert(tw_search(three.data(),3,n,&opt,edges,3,&edge_count)==TW_OK && edge_count==3);
    size_t groups[3], originals[3];
    assert(tw_groups(three.data(),3,n,edges,edge_count,groups,originals)==TW_OK);
    assert(groups[0]==groups[1] && groups[1]==groups[2]);
    assert(originals[0]==originals[1] && originals[1]==originals[2] && originals[0]!=2);
    constexpr size_t many=2000;
    std::vector<double> all(many*n);
    for (size_t k=0;k<many;++k) for (size_t i=0;i<n;++i) all[k*n+i]=random_value();
    for (size_t k=0;k<20;++k) {
        const size_t shift = 1 + k % 5;
        for (size_t i=0;i<n;++i)
            all[2*k*n+i] = std::sin(static_cast<double>(i)*(0.012+0.003*k)) + 0.1*random_value();
        for (size_t i=0;i<n;++i)
            all[(2*k+1)*n+i] = i >= shift ? all[2*k*n+i-shift] : std::numeric_limits<double>::quiet_NaN();
    }
    std::vector<tw_result> results(10000);
    const auto start = std::chrono::steady_clock::now();
    assert(tw_search(all.data(),many,n,&opt,results.data(),results.size(),&found)==TW_OK);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    size_t delayed_found = 0;
    for (size_t k=0;k<20;++k) {
        bool got=false;
        for (size_t i=0;i<found;++i) if (results[i].first==2*k && results[i].second==2*k+1 && results[i].verdict==TW_VERDICT_DELAYED && results[i].evidence.lag==static_cast<int>(1+k%5)) got=true;
        delayed_found += got ? 1 : 0;
    }
    assert(delayed_found==20);
    std::printf("2000 signals: delayed twins %zu/20; %.3f seconds\n", delayed_found, seconds);
    std::puts("exact 1/1; rescaled 1/1; delayed 1/1; quantised 1/1; deadband 1/1");
    std::puts("honest neighbours wrongly reported: 0/1");
    std::puts("hostile inputs passed");
    return 0;
}
