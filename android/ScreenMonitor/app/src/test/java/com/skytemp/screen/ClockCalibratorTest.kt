package com.skytemp.screen

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

class ClockCalibratorTest {
    @Test
    fun rtcSecondsPlaceRowsThatHadNoUnixTime() {
        val sync = 1_700_000_900L
        val rows = listOf(
            sample(1, 1, FLAG_REBOOT),
            sample(2, 300, 0),
            sample(3, 900, 0),
            clockSync(4, sync, rtc = 1200),
        )
        val times = calibrateTimestamps(rows)
        assertEquals(sync - 1199, times[1])
        assertEquals(sync - 900, times[2])
        assertEquals(sync - 300, times[3])
        assertEquals(600L, times.getValue(3) - times.getValue(2))
    }

    @Test
    fun laterSyncStretchesTimestampsAlreadyStored() {
        val first = 1_700_000_000L
        val rows = listOf(
            clockSync(1, first, rtc = 10),
            sample(2, first + 300, FLAG_TIME_VALID),
            sample(3, first + 600, FLAG_TIME_VALID),
            clockSync(4, first + 909, rtc = 910, drift = 9),
        )
        val times = calibrateTimestamps(rows)
        assertEquals(first + 303, times[2])
        assertEquals(first + 606, times[3])
    }

    @Test
    fun rowsAfterTheLatestSyncKeepTheLoggerTime() {
        val first = 1_700_000_000L
        val rows = listOf(
            clockSync(1, first, rtc = 10),
            sample(2, first + 300, FLAG_TIME_VALID),
        )
        assertEquals(first + 300, calibrateTimestamps(rows).getValue(2))
    }

    @Test
    fun oldLogsWithEveryTimestampZeroStayUntimed() {
        val rows = listOf(
            sample(1, 0, FLAG_REBOOT),
            sample(2, 0, 0),
            sample(3, 0, 0),
            clockSync(4, 1_700_000_000L, rtc = 0),
        )
        val times = calibrateTimestamps(rows)
        assertFalse(times.containsKey(2))
        assertFalse(times.containsKey(3))
    }

    @Test
    fun anUnknownDriftLeavesStoredTimesAlone() {
        val first = 1_700_000_000L
        val rows = listOf(
            clockSync(1, first, rtc = 10),
            sample(2, first + 300, FLAG_TIME_VALID),
            clockSync(4, first + 900, rtc = 910, drift = Short.MIN_VALUE.toInt()),
        )
        assertEquals(first + 300, calibrateTimestamps(rows).getValue(2))
    }

    @Test
    fun aRebootStartsANewClock() {
        val second = 1_800_000_000L
        val rows = listOf(
            sample(1, 300, 0),
            sample(2, 0, FLAG_REBOOT),
            sample(3, 300, 0),
            clockSync(4, second, rtc = 600),
        )
        val times = calibrateTimestamps(rows)
        assertFalse(times.containsKey(1))
        assertEquals(second - 300, times[3])
    }

    private fun sample(sequence: Long, raw: Long, flags: Int) =
        CalSample(sequence, raw, flags, 0, 0, 3700)

    private fun clockSync(sequence: Long, unix: Long, rtc: Long, drift: Int = 0) =
        CalSample(
            sequence = sequence,
            rawTimestamp = unix,
            flags = FLAG_CLOCK_SYNC or FLAG_TIME_VALID or FLAG_TEMP_INVALID or FLAG_HUMIDITY_INVALID or FLAG_PRESSURE_INVALID,
            tempCenti = (rtc and 0xFFFF).toInt().toShort().toInt(),
            humidityCenti = ((rtc shr 16) and 0xFFFF).toInt(),
            batteryMv = drift and 0xFFFF,
        )
}
