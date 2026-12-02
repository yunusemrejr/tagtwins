# tagtwins

tagtwins finds signals that have different names but are secretly showing the same sensor.

In technical terms: duplicate and redundant tag detection in a historian export. It finds exact, rescaled and delayed copies of one signal.

## The problem, explained simply

Picture a house with a thermometer display for each room, where by a wiring mistake the display labelled "bedroom" shows the kitchen's thermometer. Both displays show sensible numbers, so nobody notices, and nobody is watching the bedroom at all. Plants make this mistake when thousands of signals are set up by copy and paste: two names end up pointing at one source, and one instrument is not being monitored. The copy can also be disguised, shown in other units or arriving a few seconds late, which makes it hard to find by eye. It usually comes to light during an incident, when the measurement that should have warned people turns out to have been a copy of another. tagtwins compares all signals in an export from the data archive and lists the pairs that are the same signal in disguise, while leaving alone honest neighbours: separate sensors that simply measure the same process.

## What you get

![Example tagtwins report](docs/report.png)

The verdict gives the number of pairs to check. Each finding names a suggested original and overlays the readings after aligning them. Pairs that are close, but not twins, are listed separately. Check the configured addresses before changing anything.

## Try it in one minute

| System | Install |
| --- | --- |
| Windows | Download the `.exe` from the [Releases page](https://github.com/yunusemrejr/tagtwins/releases/latest) and double-click it. |
| Windows PowerShell | `irm https://raw.githubusercontent.com/yunusemrejr/tagtwins/main/install.ps1 \| iex` |
| macOS or Linux | `curl -fsSL https://raw.githubusercontent.com/yunusemrejr/tagtwins/main/install.sh \| sh` |

Run `tagtwins demo` in an empty folder. The synthetic six-hour recording contains 120 signals and five planted pairs: `TI-101.PV` / `REACTOR1_TEMP`, `PI-204.PV` / `PI-204A.PV` and `LI-415.PV` / `TANK4_LEVEL` have identical values; `TI-310.PV` / `TI-310_F.PV` are Celsius and Fahrenheit; and `HIST.FI120` follows `FI-120.PV` by 15 s. Separate sensors measuring the same process should not be reported as twins.

The terminal prints:

```text
5 pairs of signals carry the same measurement under two names; 105 signals have no twin; 5 could not be judged.
TI-101.PV and REACTOR1_TEMP: same values; suggested original TI-101.PV
PI-204.PV and PI-204A.PV: same values; suggested original PI-204.PV
TI-310.PV and TI-310_F.PV: same signal in other units: x 1.8 + 32 (Celsius to Fahrenheit); suggested original TI-310.PV
FI-120.PV and HIST.FI120: same signal 15 s later; suggested original FI-120.PV
LI-415.PV and TANK4_LEVEL: same values; suggested original LI-415.PV
5 constant signals skipped: LI-615.PV, TI-616.PV, PI-617.PV, FI-618.PV, LI-619.PV
Report: ./tagtwins-demo.tagtwins.html
```

The binaries are not code-signed: Windows SmartScreen may require More info > Run anyway; on macOS a browser download may need `xattr -d com.apple.quarantine <file>`.

## Use it on your own data

Export a recording from your historian (the plant's data archive) as a CSV file. Use a time column and one column per signal, for example:

```csv
time,temperature A,temperature B
2024-03-05T08:00:00Z,20.1,68.18
2024-03-05T08:00:05Z,20.2,68.36
```

Run `tagtwins export.csv`. By default, a pair needs at least 200 common samples. The report is written next to the input as `export.tagtwins.html` and opened in a browser when the output is a terminal. A script receives exit code 0 if no twins were found, 1 if twins were found, or 2 if the program could not run.

| Option | Purpose |
| --- | --- |
| `--min-samples 200` | Minimum common samples |
| `--max-lag 5m` | Largest delay to search |
| `--json` | Print machine-readable results and write no HTML report |
| `--export twins.csv` | Write twin pairs as CSV without overwriting a file |
| `--out report.html` | Choose the report path |
| `--no-open` | Do not open a browser |

## How to read the result

- **Verdict:** The number of twin pairs tells you where to begin checking the configuration.
- **Pair and relation:** Compare the two names and whether the readings are identical, rescaled or delayed. A unit conversion and its fitted scale and offset explain how the readings correspond; delay shows how far one follows the other.
- **Suggested original:** This is inferred from the data, not from the configured source address. It is a suggestion, not proof.
- **Chart:** The two signals drawn over each other after the delay and the unit conversion are undone. Twins lie on one line.
- **Match of changes:** How closely the small changes from one reading to the next agree, from 0 to 1. Two separate instruments can share a process trend without sharing these small changes, so a value near 1 is the sign of a copy.
- **Close, but not twins:** Pairs that follow the same trend while their small changes differ: usually separate sensors on the same process. They are listed so you can see what was considered.
- **Could not be judged:** Constant signals and signals with too few readings cannot be compared; they are listed by name.

Check source addresses, engineering records and instruments before changing configuration.

## How it works

1. It puts every signal on one common timeline, using the usual gap between readings as the step. Missing readings stay missing; nothing is filled in.
2. For each signal it looks at the small changes from one reading to the next. Two separate sensors on one pipe share the slow trend, but each has its own flicker. A copy carries the same flicker.
3. It compares pairs of signals: do the small changes match? With more than 400 signals a coarse first pass picks the pairs worth a close look.
4. If the changes do not match as recorded, it shifts one signal against the other, up to five minutes by default, to find a copy that arrives late.
5. It fits a straight line between the two signals to describe a change of units, such as Celsius to Fahrenheit.
6. Pairs whose small changes match almost perfectly are reported as twins. Pairs that share only the trend are listed apart as close, but not twins.
7. For each pair it suggests an original: the one that moves first, or else the one recorded in finer steps, or else the one that comes first in the file.

The exact rules, thresholds and limits are in [docs/how-it-works.md](docs/how-it-works.md).

## What it cannot do

- A heavily quantised copy, with about eight levels, or one passed through a wide deadband of about 10% of its range can be missed.
- Two separate sensors on the same pipe can look like twins when the process barely moves. A smooth shared trend or similar repeating cycles can also produce a false match. Inspect the configuration, not just the correlation.
- A copy with a nonlinear conversion may not be found by a straight-line fit.
- A copy delayed longer than the searched range will not be found at its true delay. A misleading match at a shorter delay is still possible.
- The suggested original comes from the recorded data, not the configuration, and can be wrong.
- Constant signals cannot be judged. Fewer than 200 common samples by default is not enough to compare a pair.
- Missing data, sampling and the coarse candidate filter can hide a genuine pair.

## Can I trust it?

- Analysis runs offline, sends no data and never writes to plant equipment. It does not change the input file.
- The same input and settings produce the same analysis. Rust application code is in `src/`, the streaming kernel is C in `core/`, and the search is C++ in `ml/`.
- Release files carry SHA-256 checksums and build provenance.
- Tests use planted twin pairs and separate sensors, including copies with unit conversion and delay, and memory-safety checks of the C and C++ code.
- Synthetic tests do not cover every plant or configuration. The tool has not yet been tried on real plant data; please report wrong or missed results as issues, with a shareable example where possible.

## Other tools that are close

- **A correlation matrix** in a spreadsheet, in pandas or in a historian's analysis add-on shows which signals move together. It cannot tell a copy from a neighbouring sensor on the same process, and it does not look for a delay.
- **[ydata-profiling](https://github.com/ydataai/ydata-profiling)** is a Python library that profiles a table and flags highly correlated columns. It is general data profiling: no comparison of the small changes, no delay search, no unit conversion.

## Build from source

You need Rust 1.82 or newer and a C and a C++ compiler.

```sh
git clone https://github.com/yunusemrejr/tagtwins
cd tagtwins
cargo build --release
```

## The family

- [tripsleuth](https://github.com/yunusemrejr/tripsleuth): after a shutdown, shows which measurements went wrong first.
- [stepdrift](https://github.com/yunusemrejr/stepdrift): finds the step of a machine cycle that is getting slower.
- [swingtune](https://github.com/yunusemrejr/swingtune): recommends how much detail a data archive can leave out for each signal.
- [fit2st](https://github.com/yunusemrejr/fit2st): learns a formula from past data and writes it as controller code.
- [cyclejitter](https://github.com/yunusemrejr/cyclejitter): checks from a network recording whether devices talk on time.
- [stopsift](https://github.com/yunusemrejr/stopsift): counts running time, cycles and short stops from one signal.
- [taggrammar](https://github.com/yunusemrejr/taggrammar): finds misspelt signal names and matches old names to new ones.
- [trialscout](https://github.com/yunusemrejr/trialscout): suggests the next machine settings to try.
- [clockmend](https://github.com/yunusemrejr/clockmend): puts two recordings with disagreeing clocks on one clock.

All ten share one small library, [plantbench](https://github.com/yunusemrejr/plantbench): the file reader, the numerics and the report pages.

## Licence and credits

MIT licence. Do what you want with it. Made by Yunus Emre Vurgun & Fable 5.2.
