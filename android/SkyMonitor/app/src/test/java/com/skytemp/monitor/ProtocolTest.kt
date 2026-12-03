package com.skytemp.monitor

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ProtocolTest {
    @Test
    fun recordRoundTripMatchesFirmwareLayout() {
        val raw = byteArrayOf(
            0x04, 0x03, 0x02, 0x01,
            0x08, 0x07, 0x06, 0x05,
            0x34, 0x12,
            0xCD.toByte(), 0xAB.toByte(),
            0xA0.toByte(), 0x0F,
            0x01, 0x00,
        )
        val rec = parseRecord(raw)
        assertEquals(0x01020304L, rec.sequence)
        assertEquals(0x05060708L, rec.timestampUtc)
        assertEquals(0x1234, rec.skyCenti)
        assertEquals(0xABCD.toShort().toInt(), rec.ambientCenti)
        assertEquals(4000, rec.batteryMv)
        assertEquals(1, rec.flags)
    }

    @Test
    fun statusCarriesDeviceId() {
        val raw = ByteArray(STATUS_BYTES)
        raw[0] = PROTOCOL_VERSION.toByte()
        raw[6] = 0xAC.toByte()
        raw[7] = 0x0F
        raw[38] = 0x44
        raw[39] = 0x33
        raw[40] = 0x22
        raw[41] = 0x11
        val status = parseStatus(raw)
        assertTrue(status != null)
        assertEquals(4012, status!!.batteryMv)
        assertEquals(false, status.charging)
        assertEquals(false, status.sampleTimeValid)
        assertEquals(0x11223344L, status.deviceLo)
        raw[36] = 1
        assertEquals(true, parseStatus(raw)!!.charging)
    }

    @Test
    fun gapAndDonePackets() {
        val gap = ByteArray(20)
        gap[0] = BATCH_GAP.toByte()
        gap[4] = 1
        gap[8] = 7
        val event = parseStream(gap)
        assertTrue(event is StreamEvent.Gap)
        assertEquals(1L, (event as StreamEvent.Gap).first)
        assertEquals(7L, event.last)
    }

    @Test
    fun livePacketMatchesFirmwareLayout() {
        val raw = byteArrayOf(4, 0x10, 0x2E, 0xFB.toByte(), 0x34, 0x08, 0x04, 0x03, 0x02, 0x01)
        val live = parseLive(raw)
        assertTrue(live != null)
        assertEquals(0x10, live!!.flags)
        assertEquals(-1234, live.skyCenti)
        assertEquals(2100, live.ambientCenti)
        assertEquals(0x01020304L, live.deviceMillis)
        assertEquals(null, parseLive(byteArrayOf(1, 0, 0, 0)))
    }

    @Test
    fun liveTraceKeepsFiveMinutes() {
        val older = LivePlot(0f, -10f)
        val kept = LivePlot(100f, -11f)
        val added = LivePlot(400f, -12f)
        val trace = appendLive(listOf(older, kept), added, nowSec = 400f)
        assertEquals(listOf(kept, added), trace)
        val range = liveYRange(listOf(-12f))
        assertTrue(range != null)
        assertTrue(range!!.first < -12f && range.second > -12f)
        assertTrue(range.second - range.first >= 1f)
    }
}
