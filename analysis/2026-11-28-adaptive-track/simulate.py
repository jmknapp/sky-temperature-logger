"""Synthetic 5-second sky from the 28 Nov 2026 minute record, replayed through the logger's adaptive sampler.

The minute log is pinned: at each logged instant the synthetic sky matches that reading
(the solid-deck hour is pinned to a smooth of the readings, because that scatter is the
sensor floor). Between logs, a two-scale Ornstein-Uhlenbeck process puts the report's
sub-minute variance on a fast correlation time. The adaptive rule is the integer
function in firmware/include/sky_types.h.

    python simulate.py

Writes results.txt and plot.json next to this file. Standard library only.
"""

import csv
import json
import math
import os
import random
from datetime import datetime, timedelta, timezone

HERE = os.path.dirname(os.path.abspath(__file__))
LOG = os.path.join(HERE, "..", "2026-11-28-broken-sky", "data", "sky-temperature2.csv")
DT = 5
CONFIGURED = 300
STEP_CENTI = 150
MIN_S = 5
OBS_NOISE_C = 0.02
DRAWS = 16
FAST_SECONDS = (8, 15, 30)
PRIMARY_FAST = 15
SEG = 1024
HOP = 512

# Published fits from the 28 Nov report: correlation(tau) = a * exp(-tau / T).
REGIME = {
    "A": {"t_slow": 8.1 * 60, "a": 0.79, "start": (12, 50), "end": (14, 45)},
        "B": {"t_slow": 30 * 60, "a": 0.999, "start": (14, 45), "end": (15, 50)},
    "C": {"t_slow": 4.0 * 60, "a": 0.71, "start": (15, 50), "end": (18, 4)},
}


def adaptive_sample_interval(configured_s, elapsed_s, delta_centi, have_previous, critical=False):
    """Integer arithmetic of the firmware rule before the 3/2 lengthening and the rough-sky memory."""
    if critical:
        return 900
    if configured_s == 0:
        configured_s = 300
    if not have_previous or elapsed_s == 0:
        return configured_s
    desired = configured_s
    if delta_centi > 0:
        raw = (STEP_CENTI * int(elapsed_s)) // int(delta_centi)
        if raw == 0:
            raw = 1
        desired = configured_s if raw > configured_s else raw
    twice = elapsed_s * 2
    if desired > twice:
        desired = twice
    floor_s = configured_s if configured_s < MIN_S else MIN_S
    if desired < floor_s:
        desired = floor_s
    if desired > configured_s:
        desired = configured_s
    return int(desired)


def check_adaptive():
    assert adaptive_sample_interval(300, 300, 0, False) == 300
    assert adaptive_sample_interval(300, 300, 2600, True, True) == 900
    assert adaptive_sample_interval(300, 300, 0, True) == 300
    assert adaptive_sample_interval(300, 5, 0, True) == 10
    assert adaptive_sample_interval(300, 160, 0, True) == 300
    assert adaptive_sample_interval(300, 300, 2600, True) == 17
    assert adaptive_sample_interval(300, 60, 2600, True) == 5
    assert adaptive_sample_interval(300, 5, 10, True) == 10
    assert adaptive_sample_interval(300, 5, 150, True) == 5


def to_centi(celsius):
    scaled = celsius * 100.0
    if scaled >= 0:
        return int(math.floor(scaled + 0.5))
    return -int(math.floor(-scaled + 0.5))


def parse_time(text):
    return datetime.fromisoformat(text.replace("Z", "+00:00")).astimezone(timezone.utc)


def load_log():
    times, sky = [], []
    with open(LOG, newline="") as handle:
        for row in csv.DictReader(handle):
            if not row["sky_temp_c"]:
                continue
            times.append(parse_time(row["timestamp_utc"]))
            sky.append(float(row["sky_temp_c"]))
    return times, sky


def clock_minutes(when):
    return when.hour * 60 + when.minute + when.second / 60.0


def regime_of(when):
    minute = clock_minutes(when)
    for name in ("A", "B", "C"):
        start = REGIME[name]["start"]
        end = REGIME[name]["end"]
        if start[0] * 60 + start[1] <= minute < end[0] * 60 + end[1]:
            return name
    return "C"


def mean(xs):
    return sum(xs) / len(xs)


def variance(xs):
    m = mean(xs)
    return sum((v - m) ** 2 for v in xs) / len(xs)


def smooth_deck(values, regimes):
    """Centered mean of the solid-deck samples. That hour's scatter is sensor noise."""
    out = values[:]
    idx = [i for i, name in enumerate(regimes) if name == "B"]
    half = 5
    for k, i in enumerate(idx):
        lo = max(0, k - half)
        hi = min(len(idx), k + half + 1)
        block = [values[idx[j]] for j in range(lo, hi)]
        out[i] = mean(block)
    return out


def gauss(rng, sigma):
    if sigma <= 0:
        return 0.0
    u1 = max(rng.random(), 1e-12)
    u2 = rng.random()
    return sigma * math.sqrt(-2.0 * math.log(u1)) * math.cos(2.0 * math.pi * u2)


def inv2(m):
    a = m[0][0] + 1e-10
    d = m[1][1] + 1e-10
    b = m[0][1]
    c = m[1][0]
    det = a * d - b * c
    if abs(det) < 1e-18:
        det = 1e-18 if det >= 0 else -1e-18
    return [[d / det, -b / det], [-c / det, a / det]]


def matmul(a, b):
    return [
        [a[0][0] * b[0][0] + a[0][1] * b[1][0], a[0][0] * b[0][1] + a[0][1] * b[1][1]],
        [a[1][0] * b[0][0] + a[1][1] * b[1][0], a[1][0] * b[0][1] + a[1][1] * b[1][1]],
    ]


def predict(x, p, phis, phif, qs, qf):
    nx = [phis * x[0], phif * x[1]]
    np_ = [
        [phis * phis * p[0][0] + qs, phis * phif * p[0][1]],
        [phis * phif * p[1][0], phif * phif * p[1][1] + qf],
    ]
    np_[0][1] = np_[1][0] = 0.5 * (np_[0][1] + np_[1][0])
    return nx, np_


def update(x, p, y, r):
    s = p[0][0] + p[0][1] + p[1][0] + p[1][1] + r
    if s < 1e-12:
        s = 1e-12
    k0 = (p[0][0] + p[0][1]) / s
    k1 = (p[1][0] + p[1][1]) / s
    innov = y - (x[0] + x[1])
    nx = [x[0] + k0 * innov, x[1] + k1 * innov]
    ikh = [[1.0 - k0, -k0], [-k1, 1.0 - k1]]
    mid = matmul(ikh, p)
    np_ = matmul(mid, [[ikh[0][0], ikh[1][0]], [ikh[0][1], ikh[1][1]]])
    np_[0][0] += r * k0 * k0
    np_[1][1] += r * k1 * k1
    np_[0][1] += r * k0 * k1
    np_[1][0] += r * k1 * k0
    np_[0][1] = np_[1][0] = 0.5 * (np_[0][1] + np_[1][0])
    return nx, np_


def filter_forward(y_obs, present, phis, phif, qs, qf, p0):
    n = len(present)
    pred_x = [None] * n
    pred_p = [None] * n
    filt_x = [None] * n
    filt_p = [None] * n
    x = [0.0, 0.0]
    p = [[p0[0], 0.0], [0.0, p0[1]]]
    pred_x[0] = x[:]
    pred_p[0] = [p[0][:], p[1][:]]
    if present[0]:
        x, p = update(x, p, y_obs[0], OBS_NOISE_C ** 2)
    filt_x[0] = x[:]
    filt_p[0] = [p[0][:], p[1][:]]
    for t in range(1, n):
        x, p = predict(filt_x[t - 1], filt_p[t - 1], phis[t], phif[t], qs[t], qf[t])
        pred_x[t] = x
        pred_p[t] = p
        if present[t]:
            x, p = update(x, p, y_obs[t], OBS_NOISE_C ** 2)
        filt_x[t] = x[:]
        filt_p[t] = [p[0][:], p[1][:]]
    return pred_x, pred_p, filt_x, filt_p


def smooth_mean(pred_x, pred_p, filt_x, filt_p, phis, phif):
    n = len(filt_x)
    out = [None] * n
    out[-1] = filt_x[-1]
    for t in range(n - 2, -1, -1):
        ft = [[phis[t + 1], 0.0], [0.0, phif[t + 1]]]
        # G = P_filt F^T inv(P_pred)
        pf = filt_p[t]
        m = [
            [pf[0][0] * ft[0][0], pf[0][1] * ft[1][1]],
            [pf[1][0] * ft[0][0], pf[1][1] * ft[1][1]],
        ]
        g = matmul(m, inv2(pred_p[t + 1]))
        dx0 = out[t + 1][0] - pred_x[t + 1][0]
        dx1 = out[t + 1][1] - pred_x[t + 1][1]
        out[t] = [
            filt_x[t][0] + g[0][0] * dx0 + g[0][1] * dx1,
            filt_x[t][1] + g[1][0] * dx0 + g[1][1] * dx1,
        ]
    return out


def build_grid(times, sky):
    regimes_obs = [regime_of(t) for t in times]
    pinned = smooth_deck(sky, regimes_obs)
    t0 = times[0]
    n_obs = len(times)
    assert all(abs((times[i] - t0).total_seconds() - 60 * i) < 0.1 for i in range(n_obs))
    n = (n_obs - 1) * (60 // DT) + 1
    when = [t0 + timedelta(seconds=i * DT) for i in range(n)]
    regime = [regime_of(t) for t in when]
    present = [False] * n
    y = [0.0] * n
    for i, value in enumerate(pinned):
        present[i * (60 // DT)] = True
        y[i * (60 // DT)] = value
    var = {}
    for name in ("A", "B", "C"):
        block = [pinned[i] for i in range(n_obs) if regimes_obs[i] == name]
        var[name] = variance(block)
    mu = mean([y[i] for i in range(n) if present[i]])
    return when, regime, present, y, var, mu, sky, regimes_obs


def dynamics(n, regime, var, t_fast):
    phis = [1.0] * n
    phif = [1.0] * n
    qs = [0.0] * n
    qf = [0.0] * n
    for t in range(1, n):
        spec = REGIME[regime[t]]
        vs = spec["a"] * var[regime[t]]
        vf = (1.0 - spec["a"]) * var[regime[t]]
        phis[t] = math.exp(-DT / spec["t_slow"])
        phif[t] = math.exp(-DT / t_fast)
        qs[t] = vs * (1.0 - phis[t] ** 2)
        qf[t] = vf * (1.0 - phif[t] ** 2)
    return phis, phif, qs, qf


def synthesize(present, y, mu, regime, var, t_fast, rng):
    n = len(present)
    phis, phif, qs, qf = dynamics(n, regime, var, t_fast)
    spec = REGIME["A"]
    p0 = (spec["a"] * var["A"], (1.0 - spec["a"]) * var["A"])
    y_anom = [y[i] - mu for i in range(n)]
    path = [[0.0, 0.0] for _ in range(n)]
    path[0] = [gauss(rng, math.sqrt(p0[0])), gauss(rng, math.sqrt(p0[1]))]
    for t in range(1, n):
        path[t] = [
            phis[t] * path[t - 1][0] + gauss(rng, math.sqrt(qs[t])),
            phif[t] * path[t - 1][1] + gauss(rng, math.sqrt(qf[t])),
        ]
    y_star = [0.0] * n
    for t in range(n):
        if not present[t]:
            continue
        fake = path[t][0] + path[t][1] + gauss(rng, OBS_NOISE_C)
        y_star[t] = y_anom[t] - fake
    pred_x, pred_p, filt_x, filt_p = filter_forward(y_star, present, phis, phif, qs, qf, p0)
    sm = smooth_mean(pred_x, pred_p, filt_x, filt_p, phis, phif)
    sky = [mu + path[t][0] + path[t][1] + sm[t][0] + sm[t][1] for t in range(n)]
    return sky


def sky_at(series, t_sec):
    if t_sec <= 0:
        return series[0]
    last = (len(series) - 1) * DT
    if t_sec >= last:
        return series[-1]
    pos = t_sec / DT
    i = int(pos)
    u = pos - i
    return series[i] * (1.0 - u) + series[i + 1] * u


def run_sampler(series, step=None):
    """step is a fixed gap. None runs the adaptive rule. Returns times and stored °C."""
    t_end = (len(series) - 1) * DT
    t = 0
    g_interval = 0
    have = False
    prev = 0
    times, values = [], []
    while t <= t_end:
        centi = to_centi(sky_at(series, t))
        times.append(t)
        values.append(centi / 100.0)
        if step is not None:
            t += step
            continue
        elapsed = CONFIGURED if g_interval == 0 else g_interval
        delta = abs(centi - prev) if have else 0
        g_interval = adaptive_sample_interval(CONFIGURED, elapsed, delta, have)
        prev = centi
        have = True
        t += g_interval
    return times, values


def reconstruct(times, values, n, hold):
    out = [0.0] * n
    j = 0
    last_t = times[-1]
    for i in range(n):
        t = i * DT
        while j + 1 < len(times) and times[j + 1] <= t:
            j += 1
        if hold or j + 1 >= len(times) or t < times[0] or t > last_t:
            out[i] = values[j]
            continue
        t0, t1 = times[j], times[j + 1]
        span = t1 - t0
        u = 0.0 if span == 0 else (t - t0) / span
        out[i] = values[j] * (1.0 - u) + values[j + 1] * u
    return out


def errors(truth, recon, mask):
    err = [abs(truth[i] - recon[i]) for i in mask]
    if not err:
        return None
    sq = [(truth[i] - recon[i]) ** 2 for i in mask]
    err.sort()
    return {
        "rmse": math.sqrt(mean(sq)),
        "p90": err[min(len(err) - 1, int(0.9 * len(err)))],
        "max": err[-1],
        "over_1_5": sum(1 for e in err if e > 1.5) / len(err),
        "over_3": sum(1 for e in err if e > 3.0) / len(err),
    }


def sample_stats(times, values):
    gaps = [times[i] - times[i - 1] for i in range(1, len(times))]
    deltas = [abs(values[i] - values[i - 1]) for i in range(1, len(values))]
    return gaps, deltas


def fft(values):
    n = len(values)
    a = [complex(v, 0.0) for v in values]
    j = 0
    for i in range(1, n):
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j ^= bit
        if i < j:
            a[i], a[j] = a[j], a[i]
    length = 2
    while length <= n:
        ang = -2.0 * math.pi / length
        wlen = complex(math.cos(ang), math.sin(ang))
        for i in range(0, n, length):
            w = 1 + 0j
            half = length // 2
            for k in range(half):
                u = a[i + k]
                v = a[i + k + half] * w
                a[i + k] = u + v
                a[i + k + half] = u - v
                w *= wlen
        length *= 2
    return a


def hann(n):
    return [0.5 * (1.0 - math.cos(2.0 * math.pi * i / (n - 1))) for i in range(n)]


WINDOW = hann(SEG)
WSS = sum(w * w for w in WINDOW)


def accumulate_spectra(series_map, acc, dt=DT):
    """series_map: name -> series, with 'truth' present. Adds one-sided Welch bins."""
    n = len(series_map["truth"])
    names = [name for name in series_map if name != "truth"]
    count = 0
    scale = dt / WSS
    for start in range(0, n - SEG + 1, HOP):
        truth = series_map["truth"][start:start + SEG]
        tm = mean(truth)
        ft = fft([(truth[i] - tm) * WINDOW[i] for i in range(SEG)])
        others = {}
        for name in names:
            block = series_map[name][start:start + SEG]
            bm = mean(block)
            others[name] = fft([(block[i] - bm) * WINDOW[i] for i in range(SEG)])
        for k in range(SEG // 2 + 1):
            fold = 1.0 if k == 0 or k == SEG // 2 else 2.0
            pxx = (ft[k].real ** 2 + ft[k].imag ** 2) * scale * fold
            slot = acc[k]
            slot["truth"] += pxx
            for name in names:
                fy = others[name][k]
                pyy = (fy.real ** 2 + fy.imag ** 2) * scale * fold
                cxy = ft[k] * fy.conjugate() * scale * fold
                slot[name] += pyy
                slot["c_" + name] += cxy
        count += 1
    return count


def new_acc():
    acc = []
    for _ in range(SEG // 2 + 1):
        acc.append({"truth": 0.0, "adaptive": 0.0, "minute": 0.0, "five": 0.0,
                    "c_adaptive": 0j, "c_minute": 0j, "c_five": 0j})
    return acc


def band_of(period):
    if 10 <= period < 60:
        return "10s-1min"
    if 60 <= period < 240:
        return "1-4min"
    if 240 <= period < 480:
        return "4-8min"
    if 480 <= period <= 2400:
        return "8-40min"
    return None


def finish_spectra(acc, windows):
    df = 1.0 / (SEG * DT)
    bands = {name: {"truth": 0.0, "adaptive": 0.0, "minute": 0.0, "five": 0.0,
                    "coh_a": 0.0, "coh_m": 0.0, "coh_f": 0.0, "w": 0.0}
             for name in ("10s-1min", "1-4min", "4-8min", "8-40min")}
    plot = []
    total = {"truth": 0.0}
    for k in range(1, SEG // 2 + 1):
        freq = k * df
        period = 1.0 / freq
        slot = acc[k]
        truth = slot["truth"] / windows
        total["truth"] += truth * df
        row = {"period": period, "truth": truth}
        weight = truth
        for name, key in (("adaptive", "a"), ("minute", "m"), ("five", "f")):
            power = slot[name] / windows
            cross = slot["c_" + name] / windows
            denom = truth * power
            coh = 0.0 if denom <= 0 else (cross.real ** 2 + cross.imag ** 2) / denom
            row[name] = power
            row["coh_" + name] = max(0.0, min(1.0, coh))
            band = band_of(period)
            if band:
                bands[band][name] += power * df
                bands[band]["coh_" + key] += coh * weight
        band = band_of(period)
        if band:
            bands[band]["truth"] += truth * df
            bands[band]["w"] += weight
        plot.append(row)
    for band in bands.values():
        if band["w"] > 0:
            for key in ("a", "m", "f"):
                band["coh_" + key] /= band["w"]
    return bands, plot, total["truth"]


def bin_spectrum(plot):
    """Geometric means for a readable spectrum, four bins per octave."""
    edges = [10.0 * (2 ** (k / 4.0)) for k in range(0, 28)]
    bins = []
    for lo, hi in zip(edges, edges[1:]):
        block = [row for row in plot if lo <= row["period"] < hi and row["period"] <= 2400]
        if not block:
            continue
        bins.append({
            "period": math.exp(mean([math.log(row["period"]) for row in block])),
            "truth": mean([row["truth"] for row in block]),
            "adaptive": mean([row["adaptive"] for row in block]),
            "minute": mean([row["minute"] for row in block]),
            "five": mean([row["five"] for row in block]),
        })
    return bins


def empty_metric_tree():
    fields = ("rmse", "p90", "max", "over_1_5", "over_3")
    tree = {}
    for sampler in ("adaptive", "minute", "five"):
        tree[sampler] = {}
        for part in ("all", "A", "B", "C"):
            tree[sampler][part] = {field: [] for field in fields}
    return tree


def summarize_metrics(tree):
    out = {}
    for sampler, parts in tree.items():
        out[sampler] = {}
        for part, fields in parts.items():
            out[sampler][part] = {}
            for field, values in fields.items():
                center = mean(values)
                out[sampler][part][field] = center
                if field == "rmse":
                    out[sampler][part]["rmse_sd"] = math.sqrt(
                        sum((v - center) ** 2 for v in values) / len(values))
    return out


def run_case(grid, t_fast, draw, keep_plot):
    when, regime, present, y, var, mu, raw, regimes_obs = grid
    rng = random.Random(20261128 + t_fast * 1000 + draw)
    truth = synthesize(present, y, mu, regime, var, t_fast, rng)
    adaptive_t, adaptive_v = run_sampler(truth)
    minute_t, minute_v = run_sampler(truth, 60)
    five_t, five_v = run_sampler(truth, 300)
    n = len(truth)
    recon = {
        "adaptive": reconstruct(adaptive_t, adaptive_v, n, hold=False),
        "minute": reconstruct(minute_t, minute_v, n, hold=False),
        "five": reconstruct(five_t, five_v, n, hold=False),
    }
    masks = {"all": list(range(n))}
    for name in ("A", "B", "C"):
        masks[name] = [i for i in range(n) if regime[i] == name]
    metrics = {}
    for sampler, series in recon.items():
        metrics[sampler] = {part: errors(truth, series, mask) for part, mask in masks.items()}
    gaps, deltas = sample_stats(adaptive_t, adaptive_v)
    gap_regimes = []
    for i in range(1, len(adaptive_t)):
        gap_regimes.append(regime_of(when[0] + timedelta(seconds=adaptive_t[i])))
    pin = []
    for i, flag in enumerate(present):
        if flag and regime[i] != "B":
            pin.append(abs(truth[i] - y[i]))
    plot = None
    if keep_plot:
        zoom0 = when[0] + timedelta(hours=4, minutes=40)
        z0 = int((zoom0 - when[0]).total_seconds() // DT)
        z1 = z0 + (20 * 60) // DT
        plot = {
            "zoom": [{
                "sec": (i - z0) * DT,
                "truth": round(truth[i], 3),
                "adaptive": round(recon["adaptive"][i], 3),
                "minute": round(recon["minute"][i], 3),
            } for i in range(z0, z1)],
            "zoom_samples": [{
                "sec": t - z0 * DT,
                "sky": round(v, 3),
            } for t, v in zip(adaptive_t, adaptive_v) if z0 * DT <= t <= z1 * DT],
            "gaps": [{
                "hour": round(7 + 50 / 60.0 + adaptive_t[i] / 3600.0, 4),
                "gap": adaptive_t[i] - adaptive_t[i - 1],
            } for i in range(1, len(adaptive_t))],
        }
    return {
        "metrics": metrics,
        "gaps": gaps,
        "deltas": deltas,
        "gap_regimes": gap_regimes,
        "n_samples": len(adaptive_t),
        "pin_max": max(pin) if pin else 0.0,
        "pin_rms": math.sqrt(mean([e * e for e in pin])) if pin else 0.0,
        "series": {"truth": truth, **recon} if keep_plot or True else None,
        "plot": plot,
        "var": variance(truth),
    }


def pool_gaps(cases):
    by = {name: [] for name in ("A", "B", "C")}
    deltas_open = []
    deltas_idle = []
    for case in cases:
        for gap, delta, name in zip(case["gaps"], case["deltas"], case["gap_regimes"]):
            by[name].append(gap)
            if gap >= CONFIGURED:
                deltas_idle.append(delta)
            else:
                deltas_open.append(delta)
    def describe(gaps):
        gaps = sorted(gaps)
        if not gaps:
            return {}
        return {
            "n": len(gaps) / len(cases),
            "mean": mean(gaps),
            "median": gaps[len(gaps) // 2],
            "at_5": sum(1 for g in gaps if g <= 5) / len(gaps),
            "at_300": sum(1 for g in gaps if g >= CONFIGURED) / len(gaps),
        }
    return {
        "by": {name: describe(gaps) for name, gaps in by.items()},
        "delta_open_median": sorted(deltas_open)[len(deltas_open) // 2],
        "delta_open_p90": sorted(deltas_open)[int(0.9 * len(deltas_open))],
        "delta_idle_median": sorted(deltas_idle)[len(deltas_idle) // 2],
        "delta_idle_p90": sorted(deltas_idle)[int(0.9 * len(deltas_idle))],
        "samples": mean([case["n_samples"] for case in cases]),
    }


def fmt(value, digits=2):
    return f"{value:.{digits}f}"


def write_results(path, grid, outcomes, spectra):
    var = grid[4]
    lines = []
    def say(text=""):
        lines.append(text)
    say("Synthetic 5 s sky from the 28 Nov 2026 minute log, tracked by the adaptive sampler")
    say("Draws per fast timescale: %d. Configured idle 300 s, step 1.50 C, floor 5 s, at most double." % DRAWS)
    say("Fast correlation times tried: %s s. Primary plots use %d s." % (
        ", ".join(str(s) for s in FAST_SECONDS), PRIMARY_FAST))
    say("Regime A slow time 8.1 min, sub-minute share 0.21. Regime C slow time 4.0 min, share 0.29.")
    say("Regime B is pinned to an 11-minute smooth: the raw 0.55 C scatter is treated as sensor noise.")
    say("Variance used for the fast scale (C^2): A %.2f, B %.3f, C %.2f" % (
        (1 - REGIME["A"]["a"]) * var["A"], (1 - REGIME["B"]["a"]) * var["B"],
        (1 - REGIME["C"]["a"]) * var["C"]))
    say("")
    for t_fast, payload in outcomes.items():
        say("-- fast correlation %d s" % t_fast)
        say("pin error on broken-sky logs: rms %.3f C, max %.3f C" % (
            mean([c["pin_rms"] for c in payload["cases"]]),
            max(c["pin_max"] for c in payload["cases"])))
        say("mean truth variance %.2f C^2" % mean([c["var"] for c in payload["cases"]]))
        gaps = payload["gaps"]
        say("adaptive samples in the morning, mean over draws: %.0f (minute log has 314, 5 min log has %d)" % (
            gaps["samples"], 1 + (len(grid[0]) - 1) // (300 // DT)))
        for name in ("A", "B", "C"):
            desc = gaps["by"][name]
            say("  regime %s gaps: mean count %.0f, mean %.0f s, median %.0f s, share at 5 s %.2f, share at 300 s %.2f" % (
                name, desc["n"], desc["mean"], desc["median"], desc["at_5"], desc["at_300"]))
        say("  |change| on gaps shorter than 300 s: median %.2f C, 90th %.2f C" % (
            gaps["delta_open_median"], gaps["delta_open_p90"]))
        say("  |change| on 300 s gaps: median %.2f C, 90th %.2f C" % (
            gaps["delta_idle_median"], gaps["delta_idle_p90"]))
        metrics = payload["metrics"]
        say("  linear reconstruction, mean over draws: RMSE ± draw-to-draw sd / 90th abs error / fraction of time off by more than 1.5 C")
        for part in ("all", "A", "B", "C"):
            cells = []
            for sampler in ("adaptive", "minute", "five"):
                row = metrics[sampler][part]
                cells.append("%s %.2f±%.2f / %.2f / %.2f" % (
                    sampler, row["rmse"], row["rmse_sd"], row["p90"], row["over_1_5"]))
            say("    %s: %s" % (part, " | ".join(cells)))
        bands = spectra[t_fast]
        say("  Welch spectrum on 85-minute pieces (C^2 in band, coherence with the truth). Slower than that is not in these bands.")
        for name in ("10s-1min", "1-4min", "4-8min", "8-40min"):
            band = bands[name]
            say("    %s truth %.2f  adaptive %.2f (coh %.2f)  minute %.2f (coh %.2f)  five %.2f (coh %.2f)" % (
                name, band["truth"], band["adaptive"], band["coh_a"],
                band["minute"], band["coh_m"], band["five"], band["coh_f"]))
        say("")
    text = "\n".join(lines) + "\n"
    with open(path, "w", newline="\n") as handle:
        handle.write(text)
    return text


def main():
    check_adaptive()
    times, sky = load_log()
    grid = build_grid(times, sky)
    outcomes = {}
    spectra = {}
    plot_payload = None
    for t_fast in FAST_SECONDS:
        cases = []
        tree = empty_metric_tree()
        acc = new_acc()
        windows = 0
        for draw in range(DRAWS):
            keep = t_fast == PRIMARY_FAST and draw == 0
            case = run_case(grid, t_fast, draw, keep)
            cases.append(case)
            for sampler in ("adaptive", "minute", "five"):
                for part in ("all", "A", "B", "C"):
                    for field, value in case["metrics"][sampler][part].items():
                        tree[sampler][part][field].append(value)
            windows += accumulate_spectra(case["series"], acc)
            if keep:
                plot_payload = case["plot"]
            del case["series"]
        bands, plot_rows, integral = finish_spectra(acc, windows)
        spectra[t_fast] = bands
        outcomes[t_fast] = {
            "cases": cases,
            "gaps": pool_gaps(cases),
            "metrics": summarize_metrics(tree),
        }
        if t_fast == PRIMARY_FAST:
            print("psd integral %.2f vs mean variance %.2f" % (integral, mean([c["var"] for c in cases])))
            plot_payload["spectrum"] = [{
                "period": round(row["period"], 2),
                "truth": row["truth"],
                "adaptive": row["adaptive"],
                "minute": row["minute"],
                "five": row["five"],
            } for row in bin_spectrum(plot_rows)]
        print("finished fast=%ss" % t_fast, flush=True)
    text = write_results(os.path.join(HERE, "results.txt"), grid, outcomes, spectra)
    with open(os.path.join(HERE, "plot.json"), "w") as handle:
        json.dump(plot_payload, handle)
    print(text)


if __name__ == "__main__":
    main()
