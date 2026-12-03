package com.skytemp.screen

const val LIVE_WINDOW_SEC = 300f

data class LivePlot(val xSec: Float, val celsius: Float)

fun appendLive(
    points: List<LivePlot>,
    point: LivePlot,
    nowSec: Float,
    windowSec: Float = LIVE_WINDOW_SEC,
): List<LivePlot> {
    val keep = nowSec - windowSec
    val out = ArrayList<LivePlot>(points.size + 1)
    for (older in points) if (older.xSec >= keep) out += older
    if (point.xSec >= keep) out += point
    return out
}

/** Y span stays at least 1 °C so a quiet room does not zoom the axis into noise. */
fun liveYRange(celsius: List<Float>): Pair<Float, Float>? {
    if (celsius.isEmpty()) return null
    var lo = celsius[0]
    var hi = celsius[0]
    for (value in celsius) {
        if (value < lo) lo = value
        if (value > hi) hi = value
    }
    if (hi - lo < 1f) {
        val mid = (hi + lo) / 2f
        lo = mid - 0.5f
        hi = mid + 0.5f
    }
    val pad = ((hi - lo) * 0.1f).coerceAtLeast(0.05f)
    return (lo - pad) to (hi + pad)
}
