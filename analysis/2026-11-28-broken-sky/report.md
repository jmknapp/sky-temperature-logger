# How fast does a broken sky change? One morning of infrared sky temperature, Columbus, Ohio, 28 November 2026

## Summary

A small battery logger pointed straight up recorded the infrared temperature of the sky once a minute for five hours on a morning of broken cloud at several heights. The sky reading ranged from −20 °C in clear gaps to +8 °C under low cloud, and it changed by 1.5 °C or more between consecutive minutes 46 % of the time.

Three time scales appear in the record:

- **A fast part, shorter than the one-minute sampling.** About 20–30 % of the variation in the broken stretches comes and goes faster than one sample. This is real cloud structure, far larger than the sensor's own noise, but one sample a minute cannot show what it looked like.
- **A cloud-element scale of 4 to 8 minutes.** Readings stay related for about 4 minutes when several cloud layers were present and about 8 minutes under broken low cloud.
- **A slow part, longer than 30 minutes.** This is the change of cloud regime through the morning, which the nearby airport reports also show.

A Fourier power spectrum of the minute samples adds little. Faster variation folds into its bins, and the record is too short for its bumps to mean anything. The logger now spaces samples between 5 and 300 seconds according to how fast the sky is changing, which reaches the fast scale. The logger's built-in "ambient" temperature tracked real air temperature until the sun reached the enclosure, then ran up to 10.7 °C high. Sky-minus-ambient differences from this record should not be trusted after about 10:50 local time.

All numbers in this report come from `analyze.py` in this folder and are listed in `results.txt`. Section 9 explains how to reproduce them.

## 1. What the instrument measures

The sensor is a Melexis MLX90614ESF-DCI infrared thermometer [1], mounted on a Seeed XIAO nRF52840 Sense board, facing the zenith. It contains a thermopile, a tiny stack of thermocouples that warms slightly when infrared radiation falls on it, behind a filter passing roughly 5.5 to 14 µm. The chip converts what it receives into an "object temperature": the temperature a perfect emitter (a blackbody) filling the view would need in order to send that much radiation. Emissivity is left at 1.0.

Pointed at the sky, the object temperature is a measure of how much infrared the atmosphere sends down:

- **A clear sky reads very cold**, here about −20 °C, because most of the 8–13 µm band is an atmospheric "window". Radiation in it comes mostly from water vapour low in the atmosphere, and much of the beam sees out to space.
- **A cloud reads close to the temperature of its base.** Cloud droplets emit almost like a blackbody, so a low cloud base a few hundred metres up reads only a little below the air temperature at the ground. Higher, colder cloud reads colder.

This is why the sky reading tracks cloud. Published methods turn longwave sky radiation into a cloud amount by comparing it with what a clear sky would give at the measured air temperature and humidity [2, 3]. This logger does not attempt that. It lacks screen-level air temperature and humidity, and its 5° beam samples a small patch overhead, where those methods use an instrument that sees the whole sky.

**The beam.** The DCI version has a 5° field of view, measured as the full angle where sensitivity falls to half [1]. The patch it sees is about 0.087 times the cloud height across:

| Cloud base | Height | Patch seen |
|---|---|---|
| 800 ft | 244 m | 21 m |
| 1,500 ft | 457 m | 40 m |
| 6,562 ft | 2,000 m | 175 m |
| 11,000 ft | 3,353 m | 293 m |

**The "ambient" reading** is the temperature of the sensor chip itself, which the MLX90614 reports alongside the object temperature. It sat inside the logger enclosure. It follows the air only while nothing else, such as sunshine on the enclosure, is warming the chip.

**How a sample is taken.** In this record the logger slept between samples, woke the sensor every 60 seconds, waited one second for it to settle, and took a single reading. Each sample is therefore a snapshot covering at most about a second of sky, not an average over the minute. The consequences of that are taken up in Section 6.

## 2. The record

| | |
|---|---|
| Site | Columbus, Ohio, ZIP 43214, about 40° N |
| Period | 12:50:18 to 18:03:18 UTC (07:50 to 13:03 EST, local time is UTC − 5 h) |
| Samples | 314 temperature rows, exactly 60 s apart, no gaps |
| Other rows | one clock-synchronisation event at 18:03:44 UTC (flags 305, no temperatures) |
| Firmware | logger build with a fixed 60 s interval; flag value 1 (timestamp valid) on every temperature row |
| Battery | 4181–4230 mV, not charging |

The CSV columns are `timestamp_utc`, `sequence`, `sky_temp_c`, `ambient_temp_c`, `battery_mv`, `charging`, `flags`. The phone app's CSV export wrote the file. The flag bits are defined in `protocol/ble_protocol.md` in this repository.

![Sky and ambient readings with airport air temperature](figures/fig1_timeseries.svg)

*Figure 1. Sky reading (blue), the logger's ambient reading (red) and air temperature at Ohio State University Airport (green dots). Shaded bands mark the three cloud regimes used below.*

## 3. What the sky was doing

Two airport weather stations give an independent account. Ohio State University Airport (KOSU) is about 3 miles from the site; John Glenn Columbus International (KCMH) is about 10 miles east. They report cloud amounts in eighths of the sky: FEW 1–2, SCT (scattered) 3–4, BKN (broken) 5–7, OVC (overcast) 8 [15], with base heights in feet above ground. The automated ceilometer only detects cloud up to 12,000 ft, so "clear" at these stations means nothing below 12,000 ft [15].

The morning divides into three regimes. The boundaries were placed where the character of the sky reading changes, then checked against the station reports.

| Regime | UTC | Local | Station reports | Sky reading |
|---|---|---|---|---|
| A, broken low cloud and mist | 12:50–14:44 | 07:50–09:44 | KOSU clear, then FEW, SCT and BKN at 800–900 ft with mist. KCMH BKN at 700 ft over BKN or OVC at 1,200 ft. | mean −5.3 °C, standard deviation 3.9 °C |
| B, solid low deck | 14:45–15:49 | 09:45–10:49 | KOSU BKN at about 800 ft with mist. KCMH OVC at 900–1,200 ft. | mean +0.2 °C, standard deviation 0.55 °C |
| C, several layers | 15:50–18:03 | 10:50–13:03 | Low cloud breaking up at 1,100–1,900 ft, a broken layer at 10,000–12,000 ft, and KCMH reporting a broken layer at 25,000 ft at 17:07. KOSU clear by 18:10. | mean −3.6 °C, standard deviation 7.8 °C |

The match is close. Under the solid deck the sky read about 0 °C, near the 1–3 °C air temperature. A base at 800 ft is only about 250 m up, and at the usual cooling rate with height (about 6.5 °C per kilometre) it would be a degree or two colder than the ground. In regime C, the sky alternated between near-freezing readings when low cloud passed, readings of −10 °C and below when the 11,000 ft layer or a gap was overhead, and −20 °C when the beam found clear sky.

Over the whole morning, 6 % of readings were below −15 °C (clear gaps), 24 % between −10 and −4 °C, and 45 % between −1 and +5 °C (low cloud).

## 4. How much it moved from minute to minute

- The median change between consecutive samples was 1.30 °C; the mean was 2.86 °C.
- 46 % of changes were 1.5 °C or more, 26 % were 3 °C or more, 14 % were 5 °C or more, and 7 % (21 changes) were 10 °C or more.
- The largest change was 26.2 °C, from −18.19 °C at 12:39 to +8.05 °C at 12:40 local time: a clear gap replaced by low cloud within one sample.

**A test of slower sampling.** Keeping only every fifth sample, as a 5-minute logger would, and drawing straight lines between them misses the true one-minute readings by 2.83 °C on average. One reading in ten is off by 7.75 °C or more, and the worst by 24.3 °C. The mean over the morning barely changes: −3.50 °C against −3.46 °C. Five-minute sampling gets the average cloudiness right and loses the individual clouds.

## 5. Tools that work with these samples

The fact that each sample is a snapshot (Section 1) matters for which tools give honest answers.

**Structure function.** This answers a simple question: if two readings are a given time apart, how different are they typically? For each separation τ ("tau") it averages the squared difference between readings τ apart, D(τ) = mean of [x(t + τ) − x(t)]². Its square root is a typical change in °C. As τ grows, readings stop being related and D(τ) levels off at twice the variance, the "ceiling", because the difference between two unrelated readings has twice the spread of either one. Turbulence studies use this tool [8], and so does geostatistics, where half of it is called the variogram [9].

**Autocorrelation.** This is the correlation between the record and itself shifted by τ, running from 1 (identical) down through 0 (unrelated). It carries the same information as the structure function in another form: D(τ) = 2 × variance × (1 − correlation(τ)) [10].

Both use only pairs of samples that were actually taken, at separations of whole minutes. Variation faster than a minute cannot make them wrong at those separations. It shows up honestly as a large difference already at τ = 1 minute.

### 5.1 Sensor noise

Under the solid deck (regime B) the sky reading scattered by 0.55 °C and successive readings were unrelated (correlation −0.24 at one minute and near 0 beyond). The structure function is flat at its ceiling at every separation. This is what pure random noise looks like, so 0.55 °C is an upper limit on the sensor's own noise in these conditions. It is small next to the 4–8 °C spreads of the broken regimes and does not affect the results below.

### 5.2 The structure function

![Structure function by regime](figures/fig2_structure_function.svg)

*Figure 2. Typical change in the sky reading against time separation, for each regime, with each regime's ceiling dashed.*

| Separation (min) | 1 | 2 | 3 | 5 | 8 | 12 | 20 | 30 | 45 | 60 | ceiling |
|---|---|---|---|---|---|---|---|---|---|---|---|
| A, typical change (°C) | 3.0 | 2.9 | 3.4 | 3.8 | 4.2 | 5.1 | 5.6 | 5.0 | 4.9 | | 5.5 |
| B | 0.8 | 0.7 | 0.7 | 0.7 | 0.7 | 0.7 | 0.7 | 0.8 | | | 0.8 |
| C | 7.3 | 8.2 | 8.4 | 9.4 | 9.1 | 9.3 | 11.1 | 11.3 | 11.8 | 12.3 | 11.0 |

Two things stand out. First, the curves for A and C start high: one minute apart, readings already differ by more than half of what unrelated readings would. Second, C keeps rising past 30 minutes and slightly exceeds its ceiling. A process that kept steady statistics would level off at the ceiling. Exceeding it shows the sky changing character within regime C itself, from low cloud to layered cloud to clearing.

### 5.3 The autocorrelation, and splitting the variance into fast and slow parts

![Autocorrelation](figures/fig3_autocorrelation.svg)

*Figure 3. Autocorrelation of the sky reading for regimes A and C, with fitted curves.*

| Lag (min) | 1 | 2 | 3 | 5 | 8 | 10 | 15 |
|---|---|---|---|---|---|---|---|
| A | 0.68 | 0.64 | 0.53 | 0.43 | 0.29 | 0.15 | −0.15 |
| C | 0.55 | 0.42 | 0.39 | 0.22 | 0.25 | 0.19 | 0.09 |

A simple model fits lags of 1 to 8 minutes well: correlation(τ) = a × exp(−τ / T). Here T is the time over which the relationship decays by a factor of e (about 2.7), and a is where the fitted curve meets zero lag. Without any faster variation, a would be 1. The amount by which a falls short of 1 is the share of the variance that decorrelates faster than the first one-minute step. Geostatisticians call this a "nugget" [9].

| Regime | T (decay time) | a | Faster than one minute, 1 − a |
|---|---|---|---|
| A, broken low cloud and mist | 8.1 min | 0.79 | 0.21 |
| C, several layers | 4.0 min | 0.71 | 0.29 |

So roughly a fifth to a third of the variance in the broken regimes changes faster than one sample. A cruder estimate, 1 minus the one-minute correlation, gives 0.32 for A and 0.45 for C. That figure also counts the first minute of the slower 4–8 minute decay, so it overstates the fast part. The fitted value is the better estimate.

### 5.4 Clear gaps and cloud passages

Counting a reading below −12 °C as clear and above −3 °C as cloud:

| Regime | Clear runs | Median length | Longest | One-sample runs | Cloud runs | Median length | Longest |
|---|---|---|---|---|---|---|---|
| A | 7 | 1 min | 2 min | 5 | 9 | 1 min | 11 min |
| C | 9 | 2 min | 7 min | 4 | 15 | 3 min | 26 min |

Most clear gaps lasted a single sample, so many were probably shorter than a minute. A minute-sampled record cannot measure them.

## 6. Why a Fourier spectrum adds little here

A power spectrum splits a signal into sine waves of different periods and reports how much variance each period carries [6, 11]. It is the natural tool for a question like "is there a preferred cloud size or a repeating cycle?". It has two problems with this record.

**Folding (aliasing).** A sampled record can only represent periods longer than two sample intervals, here 2 minutes; this limit is the Nyquist period [4]. Variation faster than that does not disappear. It reappears disguised as slower variation, the same effect that makes a filmed wagon wheel seem to turn slowly backwards. Section 5.3 found that 20–30 % of the variance is faster than a minute. That variance spreads across the spectrum's bins and looks like slow variation that was never there. The structure function and autocorrelation suffer no such disguise, because they only compare readings that were actually taken.

**Too little record.** Spectra of short records are noisy. The standard remedy, Welch's method [5], cuts the record into overlapping windows, applies a taper to each (here a Hann window [6]) and averages their spectra. Regime C yields only three 64-minute windows, so each point of its spectrum is uncertain by roughly a factor of 0.4 to 5 at 95 % confidence [11].

![Power spectrum](figures/fig4_spectrum.svg)

*Figure 4. Welch power spectrum of the sky reading, regime C and the whole morning.*

Within those limits, power falls with frequency. Fitting a straight line on log-log axes over periods of 4 to 32 minutes gives a slope of −0.83 for regime C and −1.26 for the whole morning. Both are shallower than the −5/3 expected for smooth turbulence [8]. Two effects flatten a spectrum like this: folded fast variance, which adds a roughly flat floor, and the sharp edges where a cloud replaces a clear gap. The bumps near 13–16 minutes and near 2.8 minutes are within the factor-of-5 uncertainty and should not be read as cycles.

## 7. The ambient reading and the sun

| UTC | Logger ambient | KOSU air | Difference |
|---|---|---|---|
| 12:50 | 0.49 °C | 1.0 °C | −0.51 °C |
| 14:08 | 3.31 °C | 2.2 °C (14:21) | +1.11 °C |
| 15:27 | 3.75 °C | 3.0 °C (15:25) | +0.75 °C |
| 16:45 | 10.19 °C | 5.0 °C | +5.19 °C |
| 18:03 | 17.69 °C | 7.0 °C (18:05) | +10.69 °C |

Until about 10:50 local time the logger's ambient reading stayed within about a degree of the airport's. After that, as the cloud broke and the sun reached the enclosure, it climbed to nearly 11 °C above the air and rose as much as 2.70 °C in a single minute. Outdoor air does not change that fast, so the logger was heating in the sun. Any sky-minus-ambient quantity in regime C reflects the enclosure more than the sky. Proper air temperature needs a shaded, ventilated instrument screen at about 1.25 to 2 m above ground [16].

## 8. What this means for sampling

The record supports three conclusions:

1. The broken sky varied on three time scales. Under a minute, faster than this record can resolve. About 4 to 8 minutes, the life of a cloud element crossing the beam. Over 30 minutes, the change of regime.
2. The fast part is real and substantial, about 20–30 % of the variance, and is not instrument noise.
3. The beam itself sets a useful limit on how fast to sample. Treating the cloud field as a pattern carried past by the wind (Taylor's "frozen turbulence" approximation [7]), the time a cloud feature takes to cross the beam is the patch size divided by the wind speed at cloud height. A 40 m patch at 1,500 ft crosses in about 4 seconds at an assumed 10 m/s wind; a 293 m patch at 11,000 ft takes about 20 to 30 seconds at a typical 10–15 m/s. Sampling every few seconds resolves those crossings. Sampling faster than about once a second adds nothing, because the sensor's settling time and the beam's width already blur finer detail.

The logger firmware now chooses each gap from the sky's recent rate of change. It aims for the sky to move about 1.5 °C before the next sample, with gaps between 5 seconds and the configured idle interval (300 s), lengthening by at most a factor of 3/2 per sample, and holding gaps at 60 seconds or under for 6 minutes after a change that itself called for a gap of 60 seconds or less. Such records have irregular spacing, so a spectrum needs either interpolation onto a regular time grid or a method built for uneven samples, such as the Lomb–Scargle periodogram [12, 13]. The structure function can be computed directly from irregular samples by grouping pairs into bins of similar separation.

## 9. Reproducing this report

Everything is in `sky-temperature-logger/analysis/2026-11-28-broken-sky/`:

| File | Contents |
|---|---|
| `data/sky-temperature2.csv` | the logger export, unchanged |
| `data/KOSU-2026-11-28.csv`, `data/KCMH-2026-11-28.csv` | airport reports, 12:00–18:30 UTC |
| `fetch_stations.py` | downloads the airport reports |
| `analyze.py` | computes every number and draws every figure |
| `results.txt` | output of `analyze.py` |
| `figures/` | Figures 1–4 as SVG |

Steps, using Python 3.8 or newer with no extra packages:

```
python fetch_stations.py   # optional; the data files are already included
python analyze.py          # rewrites results.txt and figures/
```

`fetch_stations.py` uses the National Weather Service API [14], which keeps about the last week of station reports at 5-minute resolution. For older dates it falls back to the Iowa Environmental Mesonet ASOS archive [17], which returns the hourly and special reports (12 for KOSU in this period) without the 5-minute ones. The archived CSVs here are the 5-minute set.

Choices that affect the numbers, all set at the top of `analyze.py`:

- Regime boundaries: 12:50, 14:45, 15:50 and 18:04 UTC.
- Clear and cloud thresholds for the run counts: below −12 °C and above −3 °C.
- The exponential fit uses lags 1–8 minutes, by least squares over a grid of decay times from 0.05 to 30 minutes.
- Welch windows are 64 samples long with 50 % overlap, a Hann taper and a straight-line trend removed from each window. The spectral slope is fitted over periods of 4–32 minutes.
- Beam footprint uses a 5° full angle.

## References

1. Melexis. *MLX90614 family datasheet: single and dual zone infra red thermometer in TO-39.* https://www.melexis.com/en/product/MLX90614/ (field of view of the ESF-DCI version, filter passband, object and ambient outputs).
2. Dürr, B., & Philipona, R. (2004). Automatic cloud amount detection by surface longwave downward radiation measurements. *Journal of Geophysical Research*, 109, D05201. https://doi.org/10.1029/2003JD004182
3. Brutsaert, W. (1975). On a derivable formula for long-wave radiation from clear skies. *Water Resources Research*, 11(5), 742–744. https://doi.org/10.1029/WR011i005p00742
4. Shannon, C. E. (1949). Communication in the presence of noise. *Proceedings of the IRE*, 37(1), 10–21. https://doi.org/10.1109/JRPROC.1949.232969
5. Welch, P. D. (1967). The use of fast Fourier transform for the estimation of power spectra: a method based on time averaging over short, modified periodograms. *IEEE Transactions on Audio and Electroacoustics*, 15(2), 70–73. https://doi.org/10.1109/TAU.1967.1161901
6. Harris, F. J. (1978). On the use of windows for harmonic analysis with the discrete Fourier transform. *Proceedings of the IEEE*, 66(1), 51–83. https://doi.org/10.1109/PROC.1978.10837
7. Taylor, G. I. (1938). The spectrum of turbulence. *Proceedings of the Royal Society A*, 164(919), 476–490. https://doi.org/10.1098/rspa.1938.0032
8. Kolmogorov, A. N. (1941; English translation 1991). The local structure of turbulence in incompressible viscous fluid for very large Reynolds numbers. *Proceedings of the Royal Society A*, 434, 9–13. https://doi.org/10.1098/rspa.1991.0075
9. Cressie, N. (1993). *Statistics for Spatial Data* (revised ed.). Wiley. Chapter 2 covers the variogram and the nugget effect.
10. Box, G. E. P., Jenkins, G. M., Reinsel, G. C., & Ljung, G. M. (2015). *Time Series Analysis: Forecasting and Control* (5th ed.). Wiley. Autocorrelation and its estimation.
11. Percival, D. B., & Walden, A. T. (1993). *Spectral Analysis for Physical Applications.* Cambridge University Press. Confidence intervals for averaged spectra.
12. Lomb, N. R. (1976). Least-squares frequency analysis of unequally spaced data. *Astrophysics and Space Science*, 39, 447–462. https://doi.org/10.1007/BF00648343
13. Scargle, J. D. (1982). Studies in astronomical time series analysis. II. Statistical aspects of spectral analysis of unevenly spaced data. *The Astrophysical Journal*, 263, 835–853. https://doi.org/10.1086/160554
14. National Weather Service. *API Web Service.* https://www.weather.gov/documentation/services-web-api (station observations endpoint `/stations/{id}/observations`).
15. Office of the Federal Coordinator for Meteorology. *Federal Meteorological Handbook No. 1: Surface Weather Observations and Reports.* Cloud amount categories and the automated-station limit of 12,000 ft.
16. World Meteorological Organization. *Guide to Instruments and Methods of Observation* (WMO-No. 8), Volume I, chapter on measurement of temperature. Screen exposure and height.
17. Iowa Environmental Mesonet, Iowa State University. *ASOS-AWOS-METAR data download.* https://mesonet.agron.iastate.edu/request/download.phtml
