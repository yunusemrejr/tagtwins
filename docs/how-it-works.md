# How tagtwins works

Two instruments on the same pipe can move together without being the same instrument. Each can add its own tiny measurement fluctuations. A copy of one instrument often carries the same fluctuations, even when its values are converted to other units or arrive later. tagtwins looks for those shared changes and presents pairs for a person to check. It cannot see the configured addresses and cannot prove which instrument supplied a data point.

## Part 1. The idea in plain words

### Put the readings on the same clock

Imagine two thermometers recorded at slightly different moments. To compare them, tagtwins places their readings on a common timeline. Where a reading is missing, there is less evidence for that pair.

### Compare the changes

If one reading goes from 20 to 21 and another from 68 to 69.8, their levels differ but their changes have the same shape. tagtwins compares each reading with the one before it. Separate instruments can follow the same rising temperature, but their small fluctuations need not match.

### Choose pairs to inspect

For a small set of signals the program compares every pair. With many signals it first makes a coarser summary, like looking at a page from a distance before reading a line closely. That saves comparisons, but a real pair can be left out at this stage.

### Try a delay

If one trend repeats another three samples later, shifting it back by three samples may make their changes line up. tagtwins tries shifts in both directions, up to the chosen limit. A shift of three samples on a five-second grid is 15 seconds.

### Describe the relationship

Celsius and Fahrenheit are different scales of temperature: multiply Celsius by 1.8 and add 32 to get Fahrenheit. tagtwins fits a line to describe a similar scale and offset for each candidate pair. It checks whether the changes match closely enough and reports the relationship and its evidence.

### Suggest an original

If one signal follows another, the earlier one is a candidate for the original. Otherwise the finer readings can be a clue. If neither decides it, the first signal in the file is used. These are clues from the recording, not knowledge of the configuration. Check the source addresses and instruments before acting.

## Part 2. The exact method

A **first difference** is the change between consecutive readings. A **correlation** measures how closely two sequences vary together, from −1 to 1; the absolute value treats opposite directions as a match. A **lag** is a shift measured in samples.

### Common time grid and usable signals

The application sorts the input by time and uses the median positive gap between adjacent timestamps as the grid step. The grid starts at the first timestamp. For each signal and grid interval it keeps the last finite reading in that interval; an empty interval remains missing, with no interpolation or carrying forward. Non-finite readings are missing; a missing value breaks the consecutive-difference chain. The default minimum is 200 samples. Constant signals and signals with too little usable data are listed as unjudged. A pair also needs enough common finite samples to be compared.

### Changes and candidates

The C kernel maintains running means, variances and covariances for both levels and consecutive differences. For up to 400 signals the search compares all pairs. Above 400, each signal is summarized by means of consecutive blocks of length twice the maximum searched delay in samples, or one sample when that delay is zero. A pair is a candidate if the absolute Pearson correlation of its block means is at least 0.8. This filter can discard a genuine pair before the detailed test.

### Delay and overlap

The application defaults to a maximum lag of five minutes, divided by the grid step and rounded down to whole samples. The zero-lag comparison must have at least the minimum sample count and at least half the grid points in common before any lag is tested. For a non-identical pair that does not already pass the zero-lag rescaled test and whose noise evidence is not weak, the search tries both lag directions up to that bound and chooses the greatest absolute difference correlation. Each shift also requires the minimum sample count and at least half the shifted overlap to have finite paired readings. If there is not enough common data, the pair has no verdict.

### Scale, offset and verdicts

The fitted line is `y = a × x + b`. A Theil–Sen estimate uses at most 256 regularly sampled positions in the aligned overlap, excluding missing pairs. A known conversion is named when its slope differs by at most 1% of the known slope and its offset differs by at most 1% of the larger of the known offset's absolute value and the standard deviation of the aligned second signal.

- Identical values at zero lag are reported as **the same values**.
- For non-identical values, more than 70% zero first differences in either signal makes the noise test weak; identity alone is trusted in that case.
- At zero lag, an absolute difference correlation of at least 0.98 is reported as **the same signal in other units**.
- At a non-zero lag, an absolute difference correlation of at least 0.95 is reported as **the same signal, later**.
- A zero-lag absolute level correlation of at least 0.9 with an absolute difference correlation below 0.5 is listed under **close, but not twins**.

Twin pairs are joined transitively into groups. For each signal, the program counts delayed pairs in which it is the later signal. The signal with the fewest such pairs is suggested as the original. Ties go to the smallest non-zero adjacent change divided by that signal's range, then the first signal in the file. It is a suggestion, not proof.

## Part 3. Limits and sources

- A copy reduced to about eight levels or passed through a deadband of about 10% of its range can be missed.
- Two separate sensors on the same pipe can look like twins, including when the process barely moves. A smooth shared trend can dominate their changes, and similar repeating cycles can align at a misleading delay. Common changes are not proof of common wiring.
- A nonlinear conversion cannot generally be described by the fitted straight line and may not be found.
- A delay longer than the searched range cannot be found at its true delay.
- Missing readings, irregular sampling and the coarse candidate filter can hide a pair. Constant signals and pairs with too little common data cannot be judged.
- Theil–Sen fitting uses a bounded sample of points and can miss rare excursions.
- The suggested original comes from the data, not the configuration, and may be wrong.

### Published methods

- Theil, H. (1950). A rank-invariant method of linear and polynomial regression analysis. *Proceedings of the Koninklijke Nederlandse Akademie van Wetenschappen* 53.
- Sen, P. K. (1968). Estimates of the regression coefficient based on Kendall's tau. *Journal of the American Statistical Association* 63.

Credit: Yunus Emre Vurgun & Fable 5.2. Licence: MIT.
