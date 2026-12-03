package com.skytemp.screen

/** One stored row, in sequence order, using the values the logger wrote. */
data class CalSample(
    val sequence: Long,
    val rawTimestamp: Long,
    val flags: Int,
    val tempCenti: Int,
    val humidityCenti: Int,
    val batteryMv: Int,
)

private const val EVENT_FLAGS = FLAG_REBOOT or FLAG_CLOCK_SYNC
private const val OLDEST_UNIX = 1_600_000_000L

/**
 * Places rows that only have an RTC second, and stretches rows that already
 * have UTC so the span between two phone clock writes matches the phone.
 * A reboot starts a new RTC, so the correction does not cross it.
 * The returned map is sequence to corrected Unix time. Rows that cannot be
 * placed are absent.
 */
fun calibrateTimestamps(rows: List<CalSample>): Map<Long, Long> {
    val out = LinkedHashMap<Long, Long>()
    if (rows.isEmpty()) return out
    var start = 0
    for (i in rows.indices) {
        if (i != start && rows[i].flags and FLAG_REBOOT != 0) {
            calibrateBoot(rows.subList(start, i), out)
            start = i
        }
    }
    calibrateBoot(rows.subList(start, rows.size), out)
    return out
}

private fun calibrateBoot(boot: List<CalSample>, out: MutableMap<Long, Long>) {
    var from = 0
    var previousUnix: Long? = null
    for (index in boot.indices) {
        val sync = boot[index]
        if (sync.flags and FLAG_CLOCK_SYNC == 0) continue
        val span = boot.subList(from, index)
        placeFromRtc(span, sync, out)
        placeFromDrift(span, previousUnix, sync, out)
        if (sync.rawTimestamp >= OLDEST_UNIX) out[sync.sequence] = sync.rawTimestamp
        previousUnix = sync.rawTimestamp
        from = index + 1
    }
    for (row in boot.subList(from, boot.size)) {
        if (row.flags and FLAG_TIME_VALID != 0 && row.flags and EVENT_FLAGS == 0 && row.rawTimestamp >= OLDEST_UNIX) {
            out[row.sequence] = row.rawTimestamp
        }
    }
}

private fun packedRtc(row: CalSample): Long {
    val lo = row.tempCenti.toLong() and 0xFFFF
    val hi = row.humidityCenti.toLong() and 0xFFFF
    return lo or (hi shl 16)
}

private fun placeFromRtc(span: List<CalSample>, sync: CalSample, out: MutableMap<Long, Long>) {
    val untimed = span.filter { it.flags and FLAG_TIME_VALID == 0 && it.flags and FLAG_CLOCK_SYNC == 0 }
    if (untimed.isEmpty()) return
    val rtcAtSync = packedRtc(sync)
    val maxRtc = untimed.maxOf { it.rawTimestamp }
    if (maxRtc == 0L && rtcAtSync == 0L && untimed.size > 1) return
    for (row in untimed) {
        if (row.rawTimestamp > rtcAtSync) continue
        val utc = sync.rawTimestamp - (rtcAtSync - row.rawTimestamp)
        if (utc >= OLDEST_UNIX) out[row.sequence] = utc
    }
}

private fun placeFromDrift(
    span: List<CalSample>,
    previousUnix: Long?,
    sync: CalSample,
    out: MutableMap<Long, Long>,
) {
    val timed = span.filter { it.flags and FLAG_TIME_VALID != 0 && it.flags and EVENT_FLAGS == 0 }
    if (timed.isEmpty()) return
    val drift = (sync.batteryMv and 0xFFFF).toShort().toInt()
    if (previousUnix == null || drift == Short.MIN_VALUE.toInt()) {
        for (row in timed) if (row.rawTimestamp >= OLDEST_UNIX) out[row.sequence] = row.rawTimestamp
        return
    }
    val loggerNow = sync.rawTimestamp - drift
    val denominator = loggerNow - previousUnix
    val numerator = sync.rawTimestamp - previousUnix
    if (denominator <= 0) {
        for (row in timed) if (row.rawTimestamp >= OLDEST_UNIX) out[row.sequence] = row.rawTimestamp
        return
    }
    for (row in timed) {
        val elapsed = row.rawTimestamp - previousUnix
        out[row.sequence] = previousUnix + elapsed * numerator / denominator
    }
}
