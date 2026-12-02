mod analyze;
mod demo;
mod ffi;
mod render;

use plantbench::launch::{self, LaunchMode};
use std::path::{Path, PathBuf};

fn json_string(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '\"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if c < ' ' => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('\"');
    out
}
fn number(n: f64) -> String {
    if n.is_finite() {
        n.to_string()
    } else {
        "null".into()
    }
}
fn duration(s: &str) -> Result<f64, String> {
    let (n, multiplier) = if let Some(v) = s.strip_suffix('m') {
        (v, 60.0)
    } else if let Some(v) = s.strip_suffix('s') {
        (v, 1.0)
    } else {
        (s, 1.0)
    };
    let n: f64 = n.parse().map_err(|_| "invalid max lag")?;
    if !n.is_finite() || n < 0.0 {
        return Err("max lag must be a non-negative duration".into());
    }
    Ok(n * multiplier)
}
fn execute() -> Result<i32, String> {
    let args: Vec<String> = std::env::args_os()
        .map(|a| a.to_string_lossy().into_owned())
        .collect();
    let mut input = None;
    let mut min_samples = 200;
    let mut max_lag = 300.0;
    let mut json = false;
    let mut export = None;
    let mut no_open = false;
    let mut out = None;
    if args.len() == 1 {
        let intro = launch::about(
            "tagtwins",
            env!("CARGO_PKG_VERSION"),
            "Find signals that may read the same sensor.",
        );
        input = match launch::resolve_input(std::env::args_os(), &intro) {
            LaunchMode::Demo => Some("demo".into()),
            LaunchMode::Path(p) | LaunchMode::Guided(Some(p)) => {
                Some(p.to_string_lossy().into_owned())
            }
            LaunchMode::Guided(None) => return Ok(0),
            LaunchMode::Error(e) => return Err(e.to_string()),
        };
    } else {
        let mut it = args.iter().skip(1);
        while let Some(arg) = it.next() {
            match arg.as_str() {
                "--help" | "-h" => {
                    println!("tagtwins [OPTIONS] <FILE|demo>\n  --min-samples N  --max-lag DURATION  --json  --export FILE  --out FILE  --no-open  --version");
                    return Ok(0);
                }
                "--version" | "-V" => {
                    println!(
                        "tagtwins {} — Yunus Emre Vurgun & Fable 5.2",
                        env!("CARGO_PKG_VERSION")
                    );
                    return Ok(0);
                }
                "--json" => json = true,
                "--no-open" => no_open = true,
                "--min-samples" => {
                    min_samples = it
                        .next()
                        .ok_or("missing min-samples")?
                        .parse()
                        .map_err(|_| "invalid min-samples")?;
                    if min_samples < 2 {
                        return Err("min-samples must be at least 2".into());
                    }
                }
                "--max-lag" => max_lag = duration(it.next().ok_or("missing max-lag")?)?,
                "--export" => export = Some(PathBuf::from(it.next().ok_or("missing export path")?)),
                "--out" => out = Some(PathBuf::from(it.next().ok_or("missing report path")?)),
                _ if arg.starts_with('-') => return Err(format!("unknown option {arg}")),
                _ if input.is_none() => input = Some(arg.clone()),
                _ => return Err("more than one input given".into()),
            }
        }
    }
    let input = input.ok_or("expected a CSV file or demo")?;
    let path = if input == "demo" {
        demo::write_demo(Path::new("."))?
    } else {
        PathBuf::from(input)
    };
    let input_canonical =
        std::fs::canonicalize(&path).map_err(|e| format!("could not open input: {e}"))?;
    for destination in [out.as_ref(), export.as_ref()].into_iter().flatten() {
        if std::fs::canonicalize(destination).ok().as_ref() == Some(&input_canonical) {
            return Err("output path must not be the input file".into());
        }
    }
    let a = analyze::analyze(&path, min_samples, max_lag)?;
    let twins: Vec<_> = a
        .pairs
        .iter()
        .filter(|p| p.status == 0 && (1..=3).contains(&p.verdict))
        .collect();
    let verdict = render::verdict(&a, &twins);
    let mut rows = Vec::new();
    for p in &a.pairs {
        if p.status != 0 {
            continue;
        }
        let x = &a.table.series[p.first].name;
        let y = &a.table.series[p.second].name;
        let relation = analyze::relation(p, a.step);
        rows.push(format!("{{\"first\":{},\"second\":{},\"verdict\":{},\"relation\":{},\"scale\":{},\"offset\":{},\"lag_seconds\":{},\"r_level\":{},\"r_noise\":{}}}", json_string(x), json_string(y), p.verdict, json_string(&relation), number(p.slope), number(p.intercept), number(p.evidence.lag as f64 * a.step), number(p.evidence.r_level), number(p.evidence.r_noise)));
    }
    if json {
        println!(
            "{{\"verdict\":{},\"pairs\":[{}]}}",
            json_string(&verdict),
            rows.join(",")
        );
    } else {
        println!("{verdict}");
        for p in &twins {
            println!(
                "{} and {}: {}; suggested original {}",
                a.table.series[p.first].name,
                a.table.series[p.second].name,
                analyze::relation(p, a.step),
                a.table.series[a.originals[p.first]].name
            );
        }
        for reason in ["constant", "too few samples"] {
            let names: Vec<_> = a
                .skipped
                .iter()
                .filter_map(|s| s.strip_suffix(&format!(": {reason}")))
                .collect();
            if !names.is_empty() {
                println!(
                    "{} {reason} signals skipped: {}",
                    names.len(),
                    names.join(", ")
                );
            }
        }
        let report_path = out.unwrap_or_else(|| path.with_extension("tagtwins.html"));
        render::write(&a, &path, &report_path, &twins, &verdict)?;
        println!("Report: {}", report_path.display());
        if launch::should_open_browser(no_open) {
            if let Err(e) = launch::open_in_browser(&report_path) {
                eprintln!("Could not open report: {e}");
            }
        }
    }
    if let Some(path) = export {
        use std::io::Write as _;
        let mut csv = String::from("first,second,relation\n");
        for p in &twins {
            let fields = [
                &a.table.series[p.first].name,
                &a.table.series[p.second].name,
                &analyze::relation(p, a.step),
            ];
            for (i, f) in fields.iter().enumerate() {
                if i > 0 {
                    csv.push(',');
                }
                csv.push('\"');
                csv.push_str(&f.replace('\"', "\"\""));
                csv.push('\"');
            }
            csv.push('\n');
        }
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&path)
            .map_err(|e| format!("could not create export {}: {e}", path.display()))?;
        file.write_all(csv.as_bytes())
            .map_err(|e| format!("could not write export: {e}"))?;
    }
    Ok(i32::from(!twins.is_empty()))
}
fn main() {
    let code = match execute() {
        Ok(code) => code,
        Err(e) => {
            eprintln!("tagtwins: {e}");
            2
        }
    };
    std::process::exit(code);
}
