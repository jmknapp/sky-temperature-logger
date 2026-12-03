"""Replay the 28 Nov synthetic sky with a slower lengthen and a rough-sky memory.

The firmware rule lengthens by at most double and has no memory. The trial rule
lengthens by at most 3/2, and after a gap whose rate wants 60 s or less it holds
a 60 s ceiling for 6 minutes. Same draws and seeds as simulate.py.

    python compare_policies.py
"""

import math
import os
import random

import simulate as sim

HERE = os.path.dirname(os.path.abspath(__file__))
HOLD_S = 360
CEILING_S = 60
SHORT_RATE_S = 60


def next_gap(configured, elapsed, delta_centi, have, grow_num, grow_den):
    """Firmware interval, with the double cap replaced by grow_num/grow_den."""
    if configured == 0:
        configured = 300
    if not have or elapsed == 0:
        return configured
    desired = configured
    if delta_centi > 0:
        raw = (sim.STEP_CENTI * int(elapsed)) // int(delta_centi)
        if raw == 0:
            raw = 1
        desired = configured if raw > configured else raw
    longer = (int(elapsed) * grow_num) // grow_den
    if desired > longer:
        desired = longer
    floor_s = configured if configured < sim.MIN_S else sim.MIN_S
    if desired < floor_s:
        desired = floor_s
    if desired > configured:
        desired = configured
    return int(desired)


def rate_is_short(elapsed, delta_centi):
    if delta_centi <= 0 or elapsed <= 0:
        return False
    raw = (sim.STEP_CENTI * int(elapsed)) // int(delta_centi)
    if raw == 0:
        raw = 1
    return raw <= SHORT_RATE_S


def run_policy(series, grow, remember):
    t_end = (len(series) - 1) * sim.DT
    t = 0
    g_interval = 0
    have = False
    prev = 0
    rough_until = -1
    times, values = [], []
    while t <= t_end:
        centi = sim.to_centi(sim.sky_at(series, t))
        times.append(t)
        values.append(centi / 100.0)
        elapsed = sim.CONFIGURED if g_interval == 0 else g_interval
        delta = abs(centi - prev) if have else 0
        if remember and have and rate_is_short(elapsed, delta):
            rough_until = t + HOLD_S
        g_interval = next_gap(sim.CONFIGURED, elapsed, delta, have, grow[0], grow[1])
        if remember and t < rough_until and g_interval > CEILING_S:
            g_interval = CEILING_S
        prev = centi
        have = True
        t += g_interval
    return times, values


def check_matches_firmware():
    cases = [
        (300, 300, 0, False),
        (300, 300, 0, True),
        (300, 5, 0, True),
        (300, 160, 0, True),
        (300, 300, 2600, True),
        (300, 60, 2600, True),
        (300, 5, 10, True),
        (300, 5, 150, True),
    ]
    for configured, elapsed, delta, have in cases:
        got = next_gap(configured, elapsed, delta, have, 2, 1)
        expect = sim.adaptive_sample_interval(configured, elapsed, delta, have)
        if got != expect:
            raise SystemExit("grow 2/1 diverges: %s -> %s, firmware %s" % (
                (configured, elapsed, delta, have), got, expect))
    if next_gap(300, 5, 0, True, 3, 2) != 7:
        raise SystemExit("3/2 of 5 s should be 7 s")
    if not rate_is_short(300, 2036):
        raise SystemExit("a 20 C step over 300 s should count as rough")
    if rate_is_short(300, 150):
        raise SystemExit("1.5 C over 300 s is the idle step, not a rough rate")


POLICIES = (
    ("firmware", (2, 1), False),
    ("slower only", (3, 2), False),
    ("memory only", (2, 1), True),
    ("slower and memory", (3, 2), True),
)


def one_draw(grid, t_fast, draw):
    when, regime, present, y, var, mu, raw, regimes_obs = grid
    rng = random.Random(20261128 + t_fast * 1000 + draw)
    truth = sim.synthesize(present, y, mu, regime, var, t_fast, rng)
    n = len(truth)
    masks = {"all": list(range(n))}
    for name in ("A", "B", "C"):
        masks[name] = [i for i in range(n) if regime[i] == name]
    out = {}
    minute_t, minute_v = sim.run_sampler(truth, 60)
    minute = sim.reconstruct(minute_t, minute_v, n, hold=False)
    out["every minute"] = {
        "err": {part: sim.errors(truth, minute, mask) for part, mask in masks.items()},
        "samples": len(minute_t),
    }
    for name, grow, remember in POLICIES:
        times, values = run_policy(truth, grow, remember)
        recon = sim.reconstruct(times, values, n, hold=False)
        gaps = [times[i] - times[i - 1] for i in range(1, len(times))]
        gap_reg = []
        for i in range(1, len(times)):
            gap_reg.append(sim.regime_of(when[0] + sim.timedelta(seconds=times[i])))
        by = {part: [] for part in ("A", "B", "C")}
        for gap, part in zip(gaps, gap_reg):
            by[part].append(gap)
        out[name] = {
            "err": {part: sim.errors(truth, recon, mask) for part, mask in masks.items()},
            "samples": len(times),
            "gaps": by,
        }
    return out


def mean(xs):
    return sum(xs) / len(xs)


def fmt_gap(gaps):
    if not gaps:
        return "none"
    ordered = sorted(gaps)
    return "n %.0f, mean %.0f s, median %.0f s, share at 300 s %.2f" % (
        len(gaps) / sim.DRAWS,
        mean(gaps),
        ordered[len(ordered) // 2],
        sum(1 for g in gaps if g >= sim.CONFIGURED) / len(gaps),
    )


def main():
    check_matches_firmware()
    times, sky = sim.load_log()
    grid = sim.build_grid(times, sky)
    lines = []

    def say(text=""):
        lines.append(text)
        print(text, flush=True)

    say("Slower lengthening and a rough-sky memory, on the same synthetic morning")
    say("Lengthen cap 3/2 instead of 2. After a rate that wants %d s or less, ceiling %d s for %d s." % (
        SHORT_RATE_S, CEILING_S, HOLD_S))
    say("Draws %d. Fast correlation times %s s." % (sim.DRAWS, ", ".join(str(s) for s in sim.FAST_SECONDS)))
    say("")
    names = ["every minute"] + [name for name, _, _ in POLICIES]
    for t_fast in sim.FAST_SECONDS:
        draws = [one_draw(grid, t_fast, draw) for draw in range(sim.DRAWS)]
        say("-- fast correlation %d s" % t_fast)
        say("  RMSE C, mean over draws ± sd / fraction of time off by more than 1.5 C")
        for part in ("all", "A", "B", "C"):
            cells = []
            for name in names:
                rmses = [draw[name]["err"][part]["rmse"] for draw in draws]
                overs = [draw[name]["err"][part]["over_1_5"] for draw in draws]
                center = mean(rmses)
                sd = math.sqrt(mean([(v - center) ** 2 for v in rmses]))
                cells.append("%s %.2f±%.2f / %.2f" % (name, center, sd, mean(overs)))
            say("    %s: %s" % (part, " | ".join(cells)))
        say("  samples, mean over draws")
        for name in names:
            say("    %s: %.0f" % (name, mean([draw[name]["samples"] for draw in draws])))
        say("  gaps by regime for firmware and for slower+memory")
        for name in ("firmware", "slower and memory"):
            say("    %s" % name)
            for part in ("A", "B", "C"):
                pooled = []
                for draw in draws:
                    pooled.extend(draw[name]["gaps"][part])
                say("      %s: %s" % (part, fmt_gap(pooled)))
        base = [draw["firmware"]["err"]["all"]["rmse"] for draw in draws]
        trial = [draw["slower and memory"]["err"]["all"]["rmse"] for draw in draws]
        better = sum(1 for a, b in zip(base, trial) if b < a)
        say("  morning RMSE lower than firmware in %d of %d draws (mean change %+.2f C)" % (
            better, sim.DRAWS, mean([b - a for a, b in zip(base, trial)])))
        say("")
    text = "\n".join(lines) + "\n"
    with open(os.path.join(HERE, "policy_results.txt"), "w", newline="\n") as handle:
        handle.write(text)


if __name__ == "__main__":
    main()
