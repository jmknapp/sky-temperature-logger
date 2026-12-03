"""Download the airport weather reports used in the report.

Standard library only. Writes data/KOSU-2026-11-28.csv and data/KCMH-2026-11-28.csv.

The National Weather Service API (api.weather.gov) keeps roughly the last
week of station reports. For older dates the script falls back to the Iowa
Environmental Mesonet ASOS archive, which keeps them indefinitely.

    python fetch_stations.py
"""

import csv
import json
import os
import sys
import urllib.parse
import urllib.request

START = "2026-11-28T12:00:00Z"
END = "2026-11-28T18:30:00Z"
STATIONS = ("KOSU", "KCMH")
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "data")
AGENT = "sky-temperature-logger report (contact: repository owner)"
FIELDS = ["timestamp_utc", "air_temp_c", "dewpoint_c", "rh_pct", "wind_kmh",
          "pressure_pa", "sky", "cloud_layers", "source"]


def get(url, accept):
    req = urllib.request.Request(url, headers={"User-Agent": AGENT, "Accept": accept})
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read().decode("utf-8")


def layers_text(layers):
    out = []
    for layer in layers or []:
        base = (layer.get("base") or {}).get("value")
        feet = "" if base is None else str(round(base * 3.281))
        out.append(f"{layer.get('amount', '')}@{feet}ft")
    return " ".join(out)


def from_nws(station):
    q = urllib.parse.urlencode({"start": START, "end": END})
    url = f"https://api.weather.gov/stations/{station}/observations?{q}"
    data = json.loads(get(url, "application/geo+json"))
    rows = []
    for f in data.get("features", []):
        p = f["properties"]
        rh = p["relativeHumidity"]["value"]
        rows.append({
            "timestamp_utc": p["timestamp"],
            "air_temp_c": p["temperature"]["value"],
            "dewpoint_c": p["dewpoint"]["value"],
            "rh_pct": None if rh is None else round(rh),
            "wind_kmh": p["windSpeed"]["value"],
            "pressure_pa": p["barometricPressure"]["value"],
            "sky": p.get("textDescription", ""),
            "cloud_layers": layers_text(p.get("cloudLayers")),
            "source": "api.weather.gov",
        })
    rows.sort(key=lambda r: r["timestamp_utc"])
    return rows


def from_iem(station):
    q = urllib.parse.urlencode([
        ("station", station[1:]),
        ("data", "tmpc"), ("data", "dwpc"), ("data", "relh"), ("data", "sknt"),
        ("data", "mslp"), ("data", "skyc1"), ("data", "skyl1"), ("data", "skyc2"),
        ("data", "skyl2"), ("data", "skyc3"), ("data", "skyl3"),
        ("year1", "2026"), ("month1", "11"), ("day1", "28"), ("hour1", "12"), ("minute1", "0"),
        ("year2", "2026"), ("month2", "11"), ("day2", "28"), ("hour2", "18"), ("minute2", "30"),
        ("tz", "Etc/UTC"), ("format", "onlycomma"), ("latlon", "no"), ("missing", "empty"),
        ("trace", "empty"), ("direct", "no"), ("report_type", "3"), ("report_type", "4"),
    ])
    text = get(f"https://mesonet.agron.iastate.edu/cgi-bin/request/asos.py?{q}", "text/csv")
    rows = []
    for r in csv.DictReader(text.splitlines()):
        layers = " ".join(
            f"{r[f'skyc{i}']}@{r[f'skyl{i}']}ft" for i in (1, 2, 3) if r.get(f"skyc{i}"))
        knots = r.get("sknt")
        rows.append({
            "timestamp_utc": r["valid"].replace(" ", "T") + ":00+00:00",
            "air_temp_c": r.get("tmpc"),
            "dewpoint_c": r.get("dwpc"),
            "rh_pct": r.get("relh"),
            "wind_kmh": "" if not knots else round(float(knots) * 1.852, 1),
            "pressure_pa": "" if not r.get("mslp") else float(r["mslp"]) * 100,
            "sky": "",
            "cloud_layers": layers,
            "source": "mesonet.agron.iastate.edu",
        })
    return rows


def main():
    os.makedirs(OUT, exist_ok=True)
    for station in STATIONS:
        try:
            rows = from_nws(station)
        except Exception as exc:
            print(f"{station}: weather.gov failed ({exc}), trying the IEM archive", file=sys.stderr)
            rows = []
        if not rows:
            rows = from_iem(station)
        path = os.path.join(OUT, f"{station}-2026-11-28.csv")
        with open(path, "w", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=FIELDS)
            w.writeheader()
            w.writerows(rows)
        print(f"{station}: {len(rows)} reports -> {path}")


if __name__ == "__main__":
    main()
