use crate::ffi::{self, Pair};
use plantbench::table::{read_series, SeriesOptions, Table};
use std::path::Path;

pub struct Analysis {
    pub table: Table,
    pub step: f64,
    pub pairs: Vec<Pair>,
    pub originals: Vec<usize>,
    pub skipped: Vec<String>,
    pub input_rows: usize,
    pub first_time: f64,
    pub last_time: f64,
}

pub fn analyze(path: &Path, min_samples: usize, max_lag_seconds: f64) -> Result<Analysis, String> {
    let input = read_series(path, &SeriesOptions::default()).map_err(|e| e.to_string())?;
    let input_rows = input.len();
    let first_time = input.time.first().copied().unwrap_or(f64::NAN);
    let last_time = input.time.last().copied().unwrap_or(f64::NAN);
    let step = input
        .median_step()
        .ok_or("at least two timestamps are required")?;
    let mut table = input.resample(step).map_err(|e| e.to_string())?;
    if !max_lag_seconds.is_finite() || max_lag_seconds < 0.0 {
        return Err("max lag must be non-negative".into());
    }
    let lag = (max_lag_seconds / step).floor();
    if lag > i32::MAX as f64 {
        return Err("max lag is too large".into());
    }
    let mut signals = Vec::new();
    let mut skipped = Vec::new();
    table.series.retain(|s| {
        let finite: Vec<f64> = s.values.iter().copied().filter(|v| v.is_finite()).collect();
        if finite.len() < min_samples {
            skipped.push(format!("{}: too few samples", s.name));
            false
        } else if finite.iter().all(|x| *x == finite[0]) {
            skipped.push(format!("{}: constant", s.name));
            false
        } else {
            signals.extend_from_slice(&s.values);
            true
        }
    });
    let (pairs, _groups, originals) = if table.series.len() < 2 {
        (
            Vec::new(),
            (0..table.series.len()).collect(),
            (0..table.series.len()).collect(),
        )
    } else {
        ffi::search(
            &signals,
            table.series.len(),
            table.len(),
            min_samples,
            lag as usize,
            step,
        )?
    };
    Ok(Analysis {
        table,
        step,
        pairs,
        originals,
        skipped,
        input_rows,
        first_time,
        last_time,
    })
}

pub fn relation(p: &Pair, step: f64) -> String {
    match p.verdict {
        1 => "same values".into(),
        2 if p.conversion == 9 => format!(
            "same signal in other units: x {} + {} (Celsius to Fahrenheit)",
            crate::render::significant(p.slope),
            crate::render::significant(p.intercept)
        ),
        2 => format!(
            "same signal in other units: x {} {} {}",
            crate::render::significant(p.slope),
            if p.intercept < 0.0 { "-" } else { "+" },
            crate::render::significant(p.intercept.abs())
        ),
        3 => format!(
            "same signal {} {}",
            crate::render::duration(p.evidence.lag as f64 * step),
            if p.evidence.lag >= 0 {
                "later"
            } else {
                "earlier"
            }
        ),
        4 => "related, separate sensors".into(),
        _ => "not judged".into(),
    }
}
