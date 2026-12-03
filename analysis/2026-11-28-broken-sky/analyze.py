"""Reproduce every number and figure in report.md.

Standard library only (Python 3.8 or newer).

    python analyze.py

Reads data/sky-temperature2.csv (the logger export) and
data/KOSU-2026-11-28.csv (written by fetch_stations.py). Writes results.txt
and figures/*.svg next to this file.
"""

import csv
import math
import os
from datetime import datetime, timedelta, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data")
FIG = os.path.join(HERE, "figures")
LOG = os.path.join(DATA, "sky-temperature2.csv")
KOSU = os.path.join(DATA, "KOSU-2026-11-28.csv")

BEAM_DEG = 5.0          # MLX90614ESF-DCI field of view, full angle at half sensitivity
CLEAR_BELOW_C = -12.0   # sky colder than this is counted as a clear gap
CLOUD_ABOVE_C = -3.0    # sky warmer than this is counted as cloud
NOISE_BAND = "B"

SEGMENTS = [
    ("A", "Broken low cloud and mist", "12:50", "14:45"),
    ("B", "Solid low deck", "14:45", "15:50"),
    ("C", "Several layers", "15:50", "18:04"),
]

out_lines = []


def say(text=""):
    print(text)
    out_lines.append(text)


# ---------------------------------------------------------------- data

def parse_time(text):
    return datetime.fromisoformat(text.replace("Z", "+00:00")).astimezone(timezone.utc)


def load_log():
    rows = list(csv.DictReader(open(LOG, newline="")))
    events = [r for r in rows if not r["sky_temp_c"] or not r["ambient_temp_c"]]
    rows = [r for r in rows if r["sky_temp_c"] and r["ambient_temp_c"]]
    t = [parse_time(r["timestamp_utc"]) for r in rows]
    sky = [float(r["sky_temp_c"]) for r in rows]
    amb = [float(r["ambient_temp_c"]) for r in rows]
    flags = [int(r["flags"]) for r in rows]
    return t, sky, amb, flags, events


def load_station():
    if not os.path.exists(KOSU):
        return [], []
    t, air = [], []
    for r in csv.DictReader(open(KOSU, newline="")):
        if r["air_temp_c"] in ("", "None"):
            continue
        t.append(parse_time(r["timestamp_utc"]))
        air.append(float(r["air_temp_c"]))
    return t, air


def minutes_of(dt):
    return dt.hour * 60 + dt.minute + dt.second / 60


def segment_index(t, start, end):
    s = minutes_of(datetime.strptime(start, "%H:%M"))
    e = minutes_of(datetime.strptime(end, "%H:%M"))
    idx = [i for i, x in enumerate(t) if s <= minutes_of(x) < e]
    return idx[0], idx[-1] + 1


# ---------------------------------------------------------------- statistics

def mean(x):
    return sum(x) / len(x)


def sd(x):
    m = mean(x)
    return math.sqrt(sum((v - m) ** 2 for v in x) / len(x))


def acf(x, lag):
    m = mean(x)
    v = sum((a - m) ** 2 for a in x)
    return sum((x[i] - m) * (x[i + lag] - m) for i in range(len(x) - lag)) / v


def structure(x, lag):
    d = [(x[i + lag] - x[i]) ** 2 for i in range(len(x) - lag)]
    return sum(d) / len(d)


def loglog_slope(xs, ys):
    lx = [math.log(a) for a in xs]
    ly = [math.log(b) for b in ys]
    mx, my = mean(lx), mean(ly)
    return sum((a - mx) * (b - my) for a, b in zip(lx, ly)) / sum((a - mx) ** 2 for a in lx)


def fit_exp(lags, values):
    """Least squares a*exp(-lag/tau) over a grid of tau. Returns (a, tau)."""
    best = None
    for k in range(5, 3001):
        tau = k / 100
        e = [math.exp(-L / tau) for L in lags]
        a = sum(v * w for v, w in zip(values, e)) / sum(w * w for w in e)
        err = sum((v - a * w) ** 2 for v, w in zip(values, e))
        if best is None or err < best[0]:
            best = (err, a, tau)
    return best[1], best[2]


def runs(x):
    found = {"clear": [], "cloud": []}
    state, length = None, 0
    for v in x:
        s = "clear" if v < CLEAR_BELOW_C else ("cloud" if v > CLOUD_ABOVE_C else None)
        if s is not None and s == state:
            length += 1
            continue
        if state is not None:
            found[state].append(length)
        state, length = s, (1 if s is not None else 0)
    if state is not None:
        found[state].append(length)
    return found


def detrend(y):
    n = len(y)
    t = list(range(n))
    mt, my = mean(t), mean(y)
    b = sum((a - mt) * (v - my) for a, v in zip(t, y)) / sum((a - mt) ** 2 for a in t)
    return [v - (my + b * (a - mt)) for a, v in zip(t, y)]


def welch(x, seg=64):
    """Welch (1967) averaged periodogram: Hann window, 50 % overlap,
    linear trend removed per window. Returns [(period_min, power)], windows."""
    w = [0.5 * (1 - math.cos(2 * math.pi * i / (seg - 1))) for i in range(seg)]
    acc = [0.0] * (seg // 2)
    count = 0
    for s in range(0, len(x) - seg + 1, seg // 2):
        y = [a * b for a, b in zip(detrend(x[s:s + seg]), w)]
        for k in range(1, seg // 2):
            re = sum(v * math.cos(2 * math.pi * k * i / seg) for i, v in enumerate(y))
            im = sum(v * math.sin(2 * math.pi * k * i / seg) for i, v in enumerate(y))
            acc[k] += re * re + im * im
        count += 1
    return [(seg / k, acc[k] / count) for k in range(1, seg // 2)], count


def interp_error(x, every):
    keep = list(range(0, len(x), every))
    err = []
    for a, b in zip(keep, keep[1:]):
        for j in range(a + 1, b):
            f = (j - a) / (b - a)
            err.append(abs(x[j] - (x[a] + f * (x[b] - x[a]))))
    err.sort()
    return mean(err), err[int(0.9 * len(err))], err[-1]


# ---------------------------------------------------------------- SVG

class Plot:
    def __init__(self, title, xlabel, ylabel, xlog=False, ylog=False, w=760, h=420,
                 legend_y=None):
        self.title, self.xlabel, self.ylabel = title, xlabel, ylabel
        self.legend_y = legend_y
        self.xlog, self.ylog, self.w, self.h = xlog, ylog, w, h
        self.left, self.right, self.top, self.bottom = 70, 20, 40, 60
        self.series, self.bands, self.notes = [], [], []

    def line(self, xs, ys, color, label, dashed=False, dots=False):
        self.series.append((xs, ys, color, label, dashed, dots))

    def band(self, x0, x1, color, label):
        self.bands.append((x0, x1, color, label))

    def _tx(self, v):
        return math.log10(v) if self.xlog else v

    def _ty(self, v):
        return math.log10(v) if self.ylog else v

    def save(self, path, xlim, ylim, xticks, yticks):
        x0, x1 = self._tx(xlim[0]), self._tx(xlim[1])
        y0, y1 = self._ty(ylim[0]), self._ty(ylim[1])
        pw = self.w - self.left - self.right
        ph = self.h - self.top - self.bottom

        def px(v):
            return self.left + (self._tx(v) - x0) / (x1 - x0) * pw

        def py(v):
            return self.top + ph - (self._ty(v) - y0) / (y1 - y0) * ph

        o = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
             f'font-family="Helvetica, Arial, sans-serif" font-size="12">',
             f'<rect width="{self.w}" height="{self.h}" fill="white"/>']
        for b0, b1, color, label in self.bands:
            o.append(f'<rect x="{px(b0):.1f}" y="{self.top}" width="{px(b1) - px(b0):.1f}" '
                     f'height="{ph}" fill="{color}" opacity="0.18"/>')
            o.append(f'<text x="{(px(b0) + px(b1)) / 2:.1f}" y="{self.top + 14}" '
                     f'text-anchor="middle" fill="#444">{label}</text>')
        for v, text in xticks:
            o.append(f'<line x1="{px(v):.1f}" y1="{self.top}" x2="{px(v):.1f}" '
                     f'y2="{self.top + ph}" stroke="#e4e4e4"/>')
            o.append(f'<text x="{px(v):.1f}" y="{self.top + ph + 16}" text-anchor="middle">{text}</text>')
        for v, text in yticks:
            o.append(f'<line x1="{self.left}" y1="{py(v):.1f}" x2="{self.left + pw}" '
                     f'y2="{py(v):.1f}" stroke="#e4e4e4"/>')
            o.append(f'<text x="{self.left - 6}" y="{py(v) + 4:.1f}" text-anchor="end">{text}</text>')
        o.append(f'<rect x="{self.left}" y="{self.top}" width="{pw}" height="{ph}" '
                 f'fill="none" stroke="#333"/>')
        for xs, ys, color, label, dashed, dots in self.series:
            pts = [(px(a), py(b)) for a, b in zip(xs, ys)
                   if xlim[0] <= a <= xlim[1] and ylim[0] <= b <= ylim[1]]
            if not pts:
                continue
            dash = ' stroke-dasharray="6 4"' if dashed else ""
            path_d = " ".join(f"{a:.1f},{b:.1f}" for a, b in pts)
            o.append(f'<polyline points="{path_d}" fill="none" stroke="{color}" '
                     f'stroke-width="1.6"{dash}/>')
            if dots:
                for a, b in pts:
                    o.append(f'<circle cx="{a:.1f}" cy="{b:.1f}" r="3" fill="{color}"/>')
        ly = self.top + 30 if self.legend_y is None else self.legend_y
        o.append(f'<rect x="{self.left + pw - 238}" y="{ly - 11}" width="232" '
                 f'height="{16 * len(self.series) + 6}" fill="white" opacity="0.9" stroke="#ccc"/>')
        for xs, ys, color, label, dashed, dots in self.series:
            dash = ' stroke-dasharray="6 4"' if dashed else ""
            o.append(f'<line x1="{self.left + pw - 230}" y1="{ly}" x2="{self.left + pw - 205}" '
                     f'y2="{ly}" stroke="{color}" stroke-width="2"{dash}/>')
            o.append(f'<text x="{self.left + pw - 198}" y="{ly + 4}">{label}</text>')
            ly += 16
        o.append(f'<text x="{self.w / 2}" y="22" text-anchor="middle" font-size="15" '
                 f'font-weight="bold">{self.title}</text>')
        o.append(f'<text x="{self.left + pw / 2}" y="{self.h - 16}" text-anchor="middle">{self.xlabel}</text>')
        o.append(f'<text transform="translate(18,{self.top + ph / 2}) rotate(-90)" '
                 f'text-anchor="middle">{self.ylabel}</text>')
        o.append("</svg>")
        with open(path, "w", encoding="utf-8") as fh:
            fh.write("\n".join(o))


# ---------------------------------------------------------------- report

def main():
    os.makedirs(FIG, exist_ok=True)
    t, sky, amb, flags, events = load_log()
    st, air = load_station()
    n = len(sky)
    gaps = [(b - a).total_seconds() for a, b in zip(t, t[1:])]
    local_offset_h = -5

    say("== 1. Record")
    say(f"temperature samples: {n}")
    say(f"first: {t[0].isoformat()}  last: {t[-1].isoformat()}  (local = UTC{local_offset_h:+d} h)")
    say(f"sample gaps (s): min {min(gaps):.0f}, max {max(gaps):.0f}")
    say(f"event rows without temperatures: {[(e['timestamp_utc'], e['flags']) for e in events]}")
    say(f"distinct flag values on temperature rows: {sorted(set(flags))}")

    say("\n== 2. Overall variability of the sky reading")
    say(f"sky min {min(sky):.2f}  max {max(sky):.2f}  mean {mean(sky):.2f}  sd {sd(sky):.2f} degC")
    steps = [abs(b - a) for a, b in zip(sky, sky[1:])]
    s_sorted = sorted(steps)
    say(f"minute-to-minute change: median {s_sorted[len(s_sorted) // 2]:.2f}, "
        f"mean {mean(steps):.2f}, max {max(steps):.2f} degC")
    big = max(range(len(steps)), key=lambda i: steps[i])
    say(f"largest change: {t[big].strftime('%H:%M')} -> {t[big + 1].strftime('%H:%M')} UTC, "
        f"{sky[big]:.2f} -> {sky[big + 1]:.2f} degC")
    for th in (1.5, 3, 5, 10):
        k = sum(1 for s in steps if s >= th)
        say(f"changes >= {th} degC: {k} of {len(steps)} ({100 * k / len(steps):.0f} %)")
    m5, p90, mx = interp_error(sky, 5)
    say(f"keep every 5th sample, interpolate the rest: mean error {m5:.2f}, "
        f"90th percentile {p90:.2f}, worst {mx:.2f} degC")
    say(f"mean of every 5th sample {mean(sky[::5]):.2f} vs all samples {mean(sky):.2f} degC")

    say("\n== 3. Logger ambient vs airport air temperature (KOSU)")
    if st:
        def nearest(dt):
            i = min(range(len(st)), key=lambda k: abs((st[k] - dt).total_seconds()))
            return air[i], st[i]
        for i in (0, n // 4, n // 2, 3 * n // 4, n - 1):
            a, when = nearest(t[i])
            say(f"{t[i].strftime('%H:%M')} UTC  logger ambient {amb[i]:5.2f}  "
                f"KOSU {a:5.2f} at {when.strftime('%H:%M')}  difference {amb[i] - a:+.2f} degC")
        jumps = [b - a for a, b in zip(amb, amb[1:])]
        say(f"largest one-minute rise of logger ambient: {max(jumps):.2f} degC")
    else:
        say("KOSU file missing; run fetch_stations.py")

    say("\n== 4. Beam footprint (5 deg full angle)")
    for feet in (800, 1500, 6562, 11000):
        h = feet * 0.3048
        say(f"cloud base {feet:>6} ft ({h:5.0f} m): footprint {2 * h * math.tan(math.radians(BEAM_DEG / 2)):5.0f} m")

    say("\n== 5. Distribution of sky readings")
    for lo, hi, label in ((-99, -15, "below -15"), (-10, -4, "-10 to -4"), (-1, 5, "-1 to +5")):
        k = sum(1 for v in sky if lo <= v < hi)
        say(f"{label:>10} degC: {100 * k / n:4.0f} %")

    say("\n== 6. Per-regime statistics (lags in minutes)")
    lags = [1, 2, 3, 5, 8, 12, 20, 30, 45, 60]
    seg_data = {}
    for key, name, start, end in SEGMENTS:
        a, b = segment_index(t, start, end)
        x = sky[a:b]
        seg_data[key] = (name, a, b, x)
        used = [L for L in lags if L < len(x) // 2]
        D = [structure(x, L) for L in used]
        ceiling = 2 * sd(x) ** 2
        lt = (t[a] + timedelta(hours=local_offset_h)).strftime("%H:%M")
        le = (t[b - 1] + timedelta(hours=local_offset_h)).strftime("%H:%M")
        say(f"\n-- {key}: {name}, {t[a].strftime('%H:%M')}-{t[b - 1].strftime('%H:%M')} UTC "
            f"({lt}-{le} local), n={len(x)}")
        say(f"   mean {mean(x):.2f}  sd {sd(x):.2f} degC")
        say("   sqrt structure function (degC): " +
            " ".join(f"{L}:{math.sqrt(d):.1f}" for L, d in zip(used, D)))
        say(f"   ceiling sqrt(2 var) = {math.sqrt(ceiling):.1f} degC")
        say(f"   share of variance changing within 1 min, D(1)/(2 var) = {D[0] / ceiling:.2f}")
        short = [(L, d) for L, d in zip(used, D) if L <= 8]
        say(f"   log-log slope of D over 1-8 min: {loglog_slope([s[0] for s in short], [s[1] for s in short]):.2f}")
        ac = {L: acf(x, L) for L in (1, 2, 3, 5, 8, 10, 15) if L < len(x) - 2}
        say("   autocorrelation: " + " ".join(f"{L}:{v:.2f}" for L, v in ac.items()))
        fit_lags = [L for L in (1, 2, 3, 4, 5, 6, 7, 8) if L < len(x) - 2]
        if key != NOISE_BAND:
            a_fit, tau = fit_exp(fit_lags, [acf(x, L) for L in fit_lags])
            say(f"   fit acf = a exp(-lag/tau) over 1-8 min: a = {a_fit:.2f}, tau = {tau:.1f} min, "
                f"fast share 1 - a = {1 - a_fit:.2f}")
        r = runs(x)
        for k2, v in r.items():
            if v:
                v = sorted(v)
                say(f"   {k2} runs: {len(v)}, median {v[len(v) // 2]} min, longest {v[-1]} min, "
                    f"one-sample runs {sum(1 for q in v if q == 1)}")

    say("\n== 7. Welch spectrum of the sky reading (64-minute windows, 50 % overlap)")
    spectra = {}
    for key, label in (("C", "Several layers"), ("all", "Whole morning")):
        x = seg_data["C"][3] if key == "C" else sky
        sp, windows = welch(x)
        spectra[key] = (label, sp)
        pts = [(1 / p, pw) for p, pw in sp if 4 <= p <= 32]
        slope = loglog_slope([q[0] for q in pts], [q[1] for q in pts])
        say(f"{label}: {windows} windows, slope of power vs frequency over 4-32 min periods = {slope:.2f}")

    # ------------------------------------------------------------ figures
    t0 = t[0]

    def hrs(dt):
        return (dt - t0).total_seconds() / 3600 + (minutes_of(t0) / 60 + local_offset_h)

    p = Plot("Sky and ambient readings, 28 Nov 2026, Columbus OH",
             "Local time (EST)", "Temperature (°C)")
    for key, name, start, end in SEGMENTS:
        _, a, b, _ = seg_data[key]
        p.band(hrs(t[a]), hrs(t[b - 1]), {"A": "#d9a441", "B": "#7a9cc6", "C": "#9c6fb0"}[key],
               f"{key}: {name}")
    p.line([hrs(x) for x in t], sky, "#1f5fa8", "Sky (MLX object)")
    p.line([hrs(x) for x in t], amb, "#c2452d", "Logger ambient (MLX die)")
    if st:
        p.line([hrs(x) for x in st], air, "#2e8b57", "Airport air temperature, KOSU", dots=True)
    p.save(os.path.join(FIG, "fig1_timeseries.svg"), (7.75, 13.1), (-22, 20),
           [(h, f"{h}:00") for h in range(8, 14)], [(v, str(v)) for v in range(-20, 21, 5)])

    p = Plot("How far the sky reading moves, by time separation",
             "Time separation (minutes, log scale)", "RMS change (°C, log scale)",
             xlog=True, ylog=True, legend_y=200)
    colors = {"A": "#d9a441", "B": "#7a9cc6", "C": "#9c6fb0"}
    for key, (name, a, b, x) in seg_data.items():
        used = [L for L in lags if L < len(x) // 2]
        p.line(used, [math.sqrt(structure(x, L)) for L in used], colors[key],
               f"{key}: {name}", dots=True)
        ceil = math.sqrt(2) * sd(x)
        p.line([1, used[-1]], [ceil, ceil], colors[key], f"{key}: ceiling", dashed=True)
    p.save(os.path.join(FIG, "fig2_structure_function.svg"), (0.9, 70), (0.4, 20),
           [(v, str(v)) for v in (1, 2, 5, 10, 20, 50)],
           [(v, str(v)) for v in (0.5, 1, 2, 5, 10, 20)])

    p = Plot("Autocorrelation of the sky reading", "Lag (minutes)", "Correlation")
    for key in ("A", "C"):
        name, a, b, x = seg_data[key]
        ls = list(range(0, 21))
        p.line(ls, [1.0] + [acf(x, L) for L in ls[1:]], colors[key], f"{key}: measured", dots=True)
        fit_lags = list(range(1, 9))
        a_fit, tau = fit_exp(fit_lags, [acf(x, L) for L in fit_lags])
        p.line([L / 4 for L in range(4, 81)], [a_fit * math.exp(-(L / 4) / tau) for L in range(4, 81)],
               colors[key], f"{key}: fit, tau {tau:.1f} min", dashed=True)
    p.save(os.path.join(FIG, "fig3_autocorrelation.svg"), (0, 20), (-0.3, 1.0),
           [(v, str(v)) for v in range(0, 21, 2)], [(v / 10, f"{v / 10:.1f}") for v in range(-2, 11, 2)])

    p = Plot("Power spectrum of the sky reading (Welch, 64-minute windows)",
             "Period (minutes, log scale)", "Power (relative, log scale)", xlog=True, ylog=True)
    for key, color in (("C", "#9c6fb0"), ("all", "#1f5fa8")):
        label, sp = spectra[key]
        sp = sorted(sp)
        p.line([q[0] for q in sp], [q[1] for q in sp], color, label, dots=True)
    p.save(os.path.join(FIG, "fig4_spectrum.svg"), (2, 70), (30, 8000),
           [(v, str(v)) for v in (2, 4, 8, 16, 32, 64)],
           [(v, str(v)) for v in (30, 100, 300, 1000, 3000)])

    with open(os.path.join(HERE, "results.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(out_lines) + "\n")


if __name__ == "__main__":
    main()
