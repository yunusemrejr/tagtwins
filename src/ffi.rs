//! Checked boundary to the C and C++ kernels.

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Evidence {
    pub n_pairs: i64,
    pub n_equal: i64,
    pub r_level: f64,
    pub r_noise: f64,
    pub lag: i32,
    pub noise_weak: i32,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Pair {
    pub first: usize,
    pub second: usize,
    pub status: i32,
    pub verdict: i32,
    pub evidence: Evidence,
    pub slope: f64,
    pub intercept: f64,
    pub conversion: i32,
}
#[repr(C)]
struct Options {
    min_samples: usize,
    max_lag: usize,
    sample_period_seconds: f64,
}
extern "C" {
    fn tw_search(
        signals: *const f64,
        n_signals: usize,
        n_samples: usize,
        options: *const Options,
        results: *mut Pair,
        capacity: usize,
        count: *mut usize,
    ) -> i32;
    fn tw_groups(
        signals: *const f64,
        n_signals: usize,
        n_samples: usize,
        results: *const Pair,
        count: usize,
        group: *mut usize,
        original: *mut usize,
    ) -> i32;
}

pub type SearchResult = (Vec<Pair>, Vec<usize>, Vec<usize>);
pub fn search(
    signals: &[f64],
    count: usize,
    samples: usize,
    min_samples: usize,
    max_lag: usize,
    step: f64,
) -> Result<SearchResult, String> {
    if count < 2
        || samples < 2
        || min_samples < 2
        || min_samples > samples
        || !step.is_finite()
        || step <= 0.0
        || count.checked_mul(samples) != Some(signals.len())
    {
        return Err("invalid signal dimensions or sampling options".into());
    }
    let capacity = count
        .checked_mul(count - 1)
        .and_then(|v| v.checked_div(2))
        .ok_or("too many signals")?;
    let mut pairs = Vec::new();
    pairs
        .try_reserve_exact(capacity)
        .map_err(|_| "not enough memory for pair results")?;
    pairs.resize(capacity, Pair::default());
    let options = Options {
        min_samples,
        max_lag,
        sample_period_seconds: step,
    };
    let mut used = 0;
    // SAFETY: the validated signal matrix and allocated output buffers have the lengths passed to C.
    let status = unsafe {
        tw_search(
            signals.as_ptr(),
            count,
            samples,
            &options,
            pairs.as_mut_ptr(),
            capacity,
            &mut used,
        )
    };
    if status != 0 || used > capacity {
        return Err(format!("signal search failed (kernel status {status})"));
    }
    pairs.truncate(used);
    let mut groups = vec![0; count];
    let mut originals = vec![0; count];
    // SAFETY: all inputs remain alive and both output arrays contain one entry per signal.
    let status = unsafe {
        tw_groups(
            signals.as_ptr(),
            count,
            samples,
            pairs.as_ptr(),
            pairs.len(),
            groups.as_mut_ptr(),
            originals.as_mut_ptr(),
        )
    };
    if status != 0 {
        return Err(format!("grouping failed (kernel status {status})"));
    }
    Ok((pairs, groups, originals))
}
