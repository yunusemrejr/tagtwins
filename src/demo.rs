use plantbench::table::format_timestamp;
use std::fmt::Write as _;
use std::path::{Path, PathBuf};

pub fn write_demo(dir: &Path) -> Result<PathBuf, String> {
    const N: usize = 4320;
    let mut state = 0x123456789abcdef_u64;
    let mut noise = || {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        (state >> 11) as f64 / 9007199254740992.0 - 0.5
    };
    let mut values = vec![vec![0.0; N]; 120];
    for (j, series) in values.iter_mut().enumerate() {
        for (i, v) in series.iter_mut().enumerate() {
            *v = 20.0
                + 4.0 * ((i as f64 * (0.001 + (j % 13) as f64 * 0.0003)) + j as f64).sin()
                + noise() * 0.5;
        }
    }
    values[1] = values[0].clone();
    values[3] = values[2].clone();
    values[5] = values[4].iter().map(|v| 1.8 * v + 32.0).collect();
    for i in 0..N {
        values[7][i] = if i >= 3 { values[6][i - 3] } else { f64::NAN };
    }
    for i in 0..N {
        let trend = 40.0 + 8.0 * (i as f64 * 0.002).sin();
        for series in &mut values[8..11] {
            series[i] = trend + 0.5 * noise();
        }
        let trend = 30.0 + 5.0 * (i as f64 * 0.003).sin();
        values[11][i] = trend + noise();
        values[12][i] = trend + noise();
        values[13][i] = (values[14][i] * 2.0).round() / 2.0;
    }
    values[14] = values[13].clone();
    for series in &mut values[115..120] {
        series.fill(42.0);
    }
    let mut csv = String::from("time");
    let planted = [
        (0, "TI-101.PV"),
        (1, "REACTOR1_TEMP"),
        (2, "PI-204.PV"),
        (3, "PI-204A.PV"),
        (4, "TI-310.PV"),
        (5, "TI-310_F.PV"),
        (6, "FI-120.PV"),
        (7, "HIST.FI120"),
        (13, "LI-415.PV"),
        (14, "TANK4_LEVEL"),
    ];
    for j in 0..120 {
        let name = planted
            .iter()
            .find(|(i, _)| *i == j)
            .map(|(_, name)| (*name).to_string())
            .unwrap_or_else(|| format!("{}-{}.PV", ["TI", "PI", "FI", "LI"][j % 4], 500 + j));
        write!(&mut csv, ",{name}").map_err(|e| e.to_string())?;
    }
    csv.push('\n');
    for i in 0..N {
        csv.push_str(&format_timestamp(1_700_000_000.0 + i as f64 * 5.0));
        for series in &values {
            if series[i].is_finite() {
                write!(&mut csv, ",{:.12}", series[i]).map_err(|e| e.to_string())?;
            } else {
                csv.push(',');
            }
        }
        csv.push('\n');
    }
    let path = dir.join("tagtwins-demo.csv");
    use std::io::Write as _;
    let mut file = std::fs::OpenOptions::new()
        .write(true)
        .create_new(true)
        .open(&path)
        .map_err(|e| format!("could not create demo {}: {e}", path.display()))?;
    file.write_all(csv.as_bytes())
        .map_err(|e| format!("could not write demo: {e}"))?;
    Ok(path)
}
