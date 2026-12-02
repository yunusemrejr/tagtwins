use std::path::Path;

use plantbench::report::{
    Block, Cell, Chart, Finding, LineChart, LineSeries, Report, Section, Severity, Table,
};
use plantbench::table::format_timestamp;

use crate::{
    analyze::{self, Analysis},
    ffi::Pair,
};

pub fn verdict(a: &Analysis, twins: &[&Pair]) -> String {
    let total = a.table.series.len() + a.skipped.len();
    if twins.is_empty() {
        return format!("No twins found among {total} signals.");
    }
    let mut paired = vec![false; a.table.series.len()];
    for p in twins {
        paired[p.first] = true;
        paired[p.second] = true;
    }
    let without = paired.iter().filter(|&&v| !v).count();
    let mut text = format!("{} pairs of signals carry the same measurement under two names; {without} signals have no twin", twins.len());
    if !a.skipped.is_empty() {
        text.push_str(&format!("; {} could not be judged", a.skipped.len()));
    }
    text.push('.');
    text
}

pub fn duration(seconds: f64) -> String {
    let minutes = (seconds.abs() / 60.0).floor();
    let rest = seconds.abs() - minutes * 60.0;
    if minutes >= 1.0 && rest > 0.0 {
        format!("{} min {} s", minutes, significant(rest))
    } else if minutes >= 1.0 {
        format!("{minutes} min")
    } else {
        format!("{} s", significant(rest))
    }
}

pub fn significant(n: f64) -> String {
    if !n.is_finite() {
        return "not available".into();
    }
    if n == 0.0 {
        return "0".into();
    }
    let exponent = n.abs().log10().floor() as i32;
    if !(-8..5).contains(&exponent) {
        let s = format!("{n:.4e}");
        let (mantissa, exponent) = s.split_once('e').unwrap();
        return format!(
            "{}e{exponent}",
            mantissa.trim_end_matches('0').trim_end_matches('.')
        );
    }
    let decimals = (4 - exponent) as usize;
    let s = format!("{n:.decimals$}");
    if s.contains('.') {
        s.trim_end_matches('0').trim_end_matches('.').to_string()
    } else {
        s
    }
}

fn original_reason(
    name: &str,
    original_delay: usize,
    other_delay: usize,
    original_resolution: f64,
    other_resolution: f64,
) -> String {
    if original_delay < other_delay {
        format!("{name} is suggested as the original because the other one lags behind it.")
    } else if original_resolution < other_resolution {
        format!("{name} is suggested as the original because its readings are finer; the other looks rounded.")
    } else {
        format!("The data shows no difference between the two, so {name} is suggested only because it comes first in the file.")
    }
}

fn resolution(values: &[f64]) -> f64 {
    let mut lo = f64::INFINITY;
    let mut hi = f64::NEG_INFINITY;
    let mut step = f64::INFINITY;
    for (i, &v) in values.iter().enumerate() {
        if !v.is_finite() {
            continue;
        }
        lo = lo.min(v);
        hi = hi.max(v);
        if i > 0 && values[i - 1].is_finite() {
            let d = (v - values[i - 1]).abs();
            if d > 0.0 {
                step = step.min(d);
            }
        }
    }
    if hi > lo && (hi - lo).is_finite() {
        step / (hi - lo)
    } else {
        f64::INFINITY
    }
}

fn finding(a: &Analysis, p: &Pair) -> Finding {
    let x = &a.table.series[p.first];
    let y = &a.table.series[p.second];
    let original = &a.table.series[a.originals[p.first]].name;
    let delay = duration(p.evidence.lag as f64 * a.step);
    let (early, late) = if p.evidence.lag < 0 {
        (&y.name, &x.name)
    } else {
        (&x.name, &y.name)
    };
    let title = match p.verdict {
        1 => format!("{} and {}: the same values", x.name, y.name),
        2 => format!("{} and {}: the same signal in other units", x.name, y.name),
        _ => format!("{} and {}: the same signal, {delay} apart", x.name, y.name),
    };
    let mut meaning = match p.verdict {
        1 => format!("{} and {} show the same readings over the whole file ({} common samples). Two names for one sensor usually come from a copied tag, a signal read over two paths, or two tags pointing at one address. Treat {original} as the one to trust, and find out where the other gets its value before you delete or rename anything.", x.name, y.name, p.evidence.n_pairs),
        2 => format!("{} is {} multiplied by {} plus {}{}. It is one measurement stored twice in different units. Dashboards, alarms and reports that use both count the same thing twice.", y.name, x.name, significant(p.slope), significant(p.intercept), if p.conversion == 9 { ", the conversion from Celsius to Fahrenheit" } else { "" }),
        _ => format!("{late} repeats {early} {delay} later. That is typical for a value copied from one system to another or read over a slower path. For anything that depends on timing, use {original}, the earlier one."),
    };
    let original_index = a.originals[p.first];
    let other_index = if original_index == p.first {
        p.second
    } else {
        p.first
    };
    let delayed_count = |index| {
        a.pairs
            .iter()
            .filter(|pair| {
                pair.status == 0
                    && pair.verdict == 3
                    && ((pair.evidence.lag > 0 && pair.second == index)
                        || (pair.evidence.lag < 0 && pair.first == index))
            })
            .count()
    };
    meaning.push(' ');
    meaning.push_str(&original_reason(
        original,
        delayed_count(original_index),
        delayed_count(other_index),
        resolution(&a.table.series[original_index].values),
        resolution(&a.table.series[other_index].values),
    ));
    let lag = p.evidence.lag.unsigned_abs() as usize;
    let mut times = Vec::new();
    let mut first = Vec::new();
    let mut second = Vec::new();
    for i in 0..a.table.len().saturating_sub(lag) {
        let xi = i + if p.evidence.lag < 0 { lag } else { 0 };
        let yi = i + if p.evidence.lag > 0 { lag } else { 0 };
        times.push(a.table.time[xi]);
        first.push(x.values[xi]);
        second.push(
            if p.slope.is_finite() && p.intercept.is_finite() && p.slope.abs() > f64::EPSILON {
                (y.values[yi] - p.intercept) / p.slope
            } else {
                y.values[yi]
            },
        );
    }
    Finding {
        severity: Severity::Warning,
        title,
        facts: vec![
            ("Relation".into(), analyze::relation(p, a.step)),
            ("Suggested original".into(), original.clone()),
            ("Common samples".into(), p.evidence.n_pairs.to_string()),
            (
                "Match of changes".into(),
                if p.evidence.r_noise.is_finite() {
                    format!("{:.4}", p.evidence.r_noise)
                } else {
                    "not available".into()
                },
            ),
        ],
        meaning,
        charts: vec![Chart::Line(LineChart {
            title: "Readings aligned for comparison".into(),
            y_label: x.unit.clone(),
            series: vec![
                LineSeries {
                    name: x.name.clone(),
                    x: times.clone(),
                    y: first,
                    ..Default::default()
                },
                LineSeries {
                    name: format!("{} (aligned)", y.name),
                    x: times,
                    y: second,
                    ..Default::default()
                },
            ],
            ..Default::default()
        })],
    }
}

pub fn write(
    a: &Analysis,
    path: &Path,
    out: &Path,
    twins: &[&Pair],
    verdict: &str,
) -> Result<(), String> {
    let name = path.file_name().unwrap_or_default().to_string_lossy();
    let hash =
        plantbench::launch::sha256_hex(path).map_err(|e| format!("could not hash input: {e}"))?;
    let generated = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(f64::NAN, |d| d.as_secs_f64());
    let period = format!(
        "{} to {}",
        format_timestamp(a.first_time),
        format_timestamp(a.last_time)
    );
    let mut r = Report::new("tagtwins", env!("CARGO_PKG_VERSION"))
        .title(&format!("Signal twins in {name}"))
        .meta("Input", &name)
        .meta(
            "Signals",
            &(a.table.series.len() + a.skipped.len()).to_string(),
        )
        .meta("Rows", &a.input_rows.to_string())
        .meta("Period", &period)
        .meta("Generated", &format_timestamp(generated))
        .meta("SHA-256", &hash[..12])
        .verdict(
            if twins.is_empty() {
                Severity::Normal
            } else {
                Severity::Warning
            },
            verdict,
        );
    for p in twins {
        r = r.finding(finding(a, p));
    }
    let mut neighbours: Vec<_> = a
        .pairs
        .iter()
        .filter(|p| p.status == 0 && p.verdict == 4)
        .collect();
    neighbours.sort_by(|x, y| {
        y.evidence
            .r_level
            .abs()
            .total_cmp(&x.evidence.r_level.abs())
    });
    let rows = neighbours
        .iter()
        .take(5)
        .map(|p| {
            vec![
                Cell::Text(format!(
                    "{} and {}",
                    a.table.series[p.first].name, a.table.series[p.second].name
                )),
                Cell::Text(if p.evidence.r_noise.is_finite() {
                    format!("{:.4}", p.evidence.r_noise)
                } else {
                    "not available".into()
                }),
                Cell::Text("similar levels but different short-term changes".into()),
            ]
        })
        .collect();
    r = r.section(Section {
        title: "Close, but not twins".into(),
        blocks: vec![
            Block::Text("Related pairs that were not accepted as twins".into()),
            Block::Table(Table {
                headers: vec!["Signals".into(), "Match of changes".into(), "Reason".into()],
                rows,
            }),
        ],
    });
    if !a.skipped.is_empty() {
        r = r.section(Section {
            title: "Could not be judged".into(),
            blocks: vec![Block::Text(a.skipped.join(", "))],
        });
    }
    r.write(out)
        .map_err(|e| format!("could not write report: {e}"))
}

#[cfg(test)]
mod tests {
    use super::{duration, original_reason, resolution, significant};

    #[test]
    fn explains_the_deciding_original_rule() {
        assert_eq!(
            original_reason("A", 0, 1, 1.0, 0.1),
            "A is suggested as the original because the other one lags behind it."
        );
        assert_eq!(original_reason("A", 0, 0, 0.1, 0.2), "A is suggested as the original because its readings are finer; the other looks rounded.");
        assert_eq!(original_reason("A", 0, 0, 0.1, 0.1), "The data shows no difference between the two, so A is suggested only because it comes first in the file.");
        assert_eq!(resolution(&[1.0, 1.5, 2.0]), 0.5);
    }

    #[test]
    fn formats_values_and_durations() {
        assert_eq!(significant(1.8), "1.8");
        assert_eq!(significant(32.0), "32");
        assert_eq!(significant(123456.0), "1.2346e5");
        assert_eq!(significant(0.00000000123456), "1.2346e-9");
        assert_eq!(duration(15.0), "15 s");
        assert_eq!(duration(125.0), "2 min 5 s");
    }
}
