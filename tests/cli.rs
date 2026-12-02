use std::process::Command;

#[test]
fn demo_finds_planted_pairs_and_json_is_deterministic() {
    let dir = std::env::temp_dir().join(format!("tagtwins-cli-{}", std::process::id()));
    std::fs::create_dir(&dir).expect("create test directory");
    let run = || {
        Command::new(env!("CARGO_BIN_EXE_tagtwins"))
            .current_dir(&dir)
            .args(["demo", "--json", "--no-open"])
            .output()
            .expect("run demo")
    };
    let first = run();
    std::fs::remove_file(dir.join("tagtwins-demo.csv")).unwrap();
    let second = run();
    assert_eq!(first.status.code(), Some(1));
    assert_eq!(first.stdout, second.stdout);
    let json = String::from_utf8(first.stdout).unwrap();
    for (a, b, verdict) in [
        ("TI-101.PV", "REACTOR1_TEMP", 1),
        ("PI-204.PV", "PI-204A.PV", 1),
        ("TI-310.PV", "TI-310_F.PV", 2),
        ("FI-120.PV", "HIST.FI120", 3),
        ("LI-415.PV", "TANK4_LEVEL", 1),
    ] {
        assert!(
            json.contains(&format!(
                "\"first\":\"{a}\",\"second\":\"{b}\",\"verdict\":{verdict}"
            )),
            "missing {a} / {b}"
        );
    }
    let pairs: Vec<_> = json.split("{\"first\":").skip(1).collect();
    let twins: Vec<_> = pairs
        .iter()
        .filter(|p| {
            p.contains("\"verdict\":1,")
                || p.contains("\"verdict\":2,")
                || p.contains("\"verdict\":3,")
        })
        .collect();
    assert_eq!(twins.len(), 5);
    let converted = pairs
        .iter()
        .find(|p| p.contains("TI-310.PV") && p.contains("TI-310_F.PV"))
        .unwrap();
    assert!(converted.contains("Celsius to Fahrenheit"));
    let field = |name: &str| -> f64 {
        converted
            .split(&format!("\"{name}\":"))
            .nth(1)
            .unwrap()
            .split(',')
            .next()
            .unwrap()
            .parse()
            .unwrap()
    };
    assert!((field("scale") - 1.8).abs() < 0.01);
    assert!((field("offset") - 32.0).abs() < 0.01);
    let delayed = pairs
        .iter()
        .find(|p| p.contains("FI-120.PV") && p.contains("HIST.FI120"))
        .unwrap();
    assert!(delayed.contains("\"lag_seconds\":15"));
    for (a, b) in [
        ("TI-508.PV", "PI-509.PV"),
        ("TI-508.PV", "FI-510.PV"),
        ("PI-509.PV", "FI-510.PV"),
    ] {
        assert!(pairs
            .iter()
            .any(|p| p.contains(a) && p.contains(b) && p.contains("\"verdict\":4")));
    }
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn malformed_file_and_existing_demo_are_rejected() {
    let dir = std::env::temp_dir().join(format!("tagtwins-invalid-{}", std::process::id()));
    std::fs::create_dir(&dir).unwrap();
    let bad = dir.join("bad.csv");
    std::fs::write(&bad, b"not a time series\n").unwrap();
    let output = Command::new(env!("CARGO_BIN_EXE_tagtwins"))
        .arg(&bad)
        .output()
        .unwrap();
    assert_eq!(output.status.code(), Some(2));
    let demo = dir.join("tagtwins-demo.csv");
    std::fs::write(&demo, b"keep this").unwrap();
    let output = Command::new(env!("CARGO_BIN_EXE_tagtwins"))
        .current_dir(&dir)
        .arg("demo")
        .output()
        .unwrap();
    assert_eq!(output.status.code(), Some(2));
    assert_eq!(std::fs::read(&demo).unwrap(), b"keep this");
    std::fs::remove_dir_all(dir).unwrap();
}

#[test]
fn bad_arguments_exit_two() {
    for args in [
        vec!["--unknown"],
        vec!["--min-samples", "0", "demo"],
        vec!["--max-lag", "bad", "demo"],
        vec!["missing-file.csv"],
    ] {
        let output = Command::new(env!("CARGO_BIN_EXE_tagtwins"))
            .args(args)
            .output()
            .unwrap();
        assert_eq!(output.status.code(), Some(2));
    }
}
