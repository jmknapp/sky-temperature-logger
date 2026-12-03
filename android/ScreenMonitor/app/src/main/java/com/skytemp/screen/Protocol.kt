package com.skytemp.screen

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.charset.StandardCharsets

const val PROTOCOL_VERSION = 1
const val RECORD_BYTES = 20
const val STATUS_BYTES = 56
const val STATUS_MARK_CHARGING = 1
const val STATUS_MARK_SAMPLE_TIME = 2
const val CONFIG_BYTES = 32
const val REQUEST_BYTES = 8
const val CLOCK_BYTES = 8

const val FLAG_TIME_VALID = 1
const val FLAG_SENSOR_ERROR = 1 shl 1
const val FLAG_BATTERY_WARN = 1 shl 2
const val FLAG_BATTERY_CRITICAL = 1 shl 3
const val FLAG_TEMP_INVALID = 1 shl 4
const val FLAG_HUMIDITY_INVALID = 1 shl 5
const val FLAG_NO_BATTERY = 1 shl 6
const val FLAG_REBOOT = 1 shl 7
const val FLAG_CLOCK_SYNC = 1 shl 8
const val FLAG_CHARGING = 1 shl 9
const val FLAG_PRESSURE_INVALID = 1 shl 10

const val OP_START = 1
const val OP_ACK = 2
const val OP_ABORT = 3
const val OP_ERASE = 4
const val OP_LIVE = 5
const val OP_LIVE_STOP = 6
const val ERASE_BUSY = 1
const val ERASE_DONE = 2
const val ERASE_FAILED = 3
const val BATCH_DATA = 1
const val BATCH_GAP = 2
const val BATCH_DONE = 3
const val BATCH_LIVE = 4
const val LIVE_BYTES = 16

val SERVICE_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0101-4c2e-4b7a-9d15-3e6c1f2a8b40")
val STATUS_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0102-4c2e-4b7a-9d15-3e6c1f2a8b40")
val REQUEST_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0103-4c2e-4b7a-9d15-3e6c1f2a8b40")
val STREAM_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0104-4c2e-4b7a-9d15-3e6c1f2a8b40")
val CONFIG_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0105-4c2e-4b7a-9d15-3e6c1f2a8b40")
val CLOCK_UUID: java.util.UUID = java.util.UUID.fromString("8a6f0106-4c2e-4b7a-9d15-3e6c1f2a8b40")
val CCCD_UUID: java.util.UUID = java.util.UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")

data class ScreenRecord(
    val sequence: Long,
    val timestampUtc: Long,
    val tempCenti: Int,
    val humidityCenti: Int,
    val pressurePa: Long,
    val batteryMv: Int,
    val flags: Int,
)

data class StatusPacket(
    val stateFlags: Int,
    val tempCenti: Int,
    val humidityCenti: Int,
    val pressurePa: Long,
    val batteryMv: Int,
    val firmwareVersion: Int,
    val recordCount: Long,
    val oldestSequence: Long,
    val newestSequence: Long,
    val unixTime: Long,
    val secondsToNextSample: Int,
    val advSecondsRemaining: Int,
    val errorBits: Long,
    val samplingIntervalS: Int,
    val charging: Boolean,
    val sampleUnix: Long,
    val sampleTimeValid: Boolean,
    val deviceLo: Long,
    val deviceHi: Long,
    val eraseState: Int = 0,
)

data class LoggerConfig(
    val samplingIntervalS: Int,
    val advDurationS: Int,
    val advIntervalMs: Int,
    val settlingMs: Int,
    val name: String,
    val radioWakeupMin: Int = 5,
)

sealed class StreamEvent {
    data class Records(val rows: List<ScreenRecord>) : StreamEvent()
    data class Gap(val first: Long, val last: Long) : StreamEvent()
    data class Done(val sent: Int, val newest: Long) : StreamEvent()
}

data class LiveReading(
    val deviceMillis: Long,
    val tempCenti: Int,
    val humidityCenti: Int,
    val pressurePa: Long,
    val flags: Int,
)

private fun ByteBuffer.u16(): Int = short.toInt() and 0xFFFF
private fun ByteBuffer.u32(): Long = int.toLong() and 0xFFFFFFFFL

fun parseRecord(bytes: ByteArray, offset: Int = 0): ScreenRecord {
    val b = ByteBuffer.wrap(bytes, offset, RECORD_BYTES).order(ByteOrder.LITTLE_ENDIAN)
    return ScreenRecord(b.u32(), b.u32(), b.short.toInt(), b.u16(), b.u32(), b.u16(), b.u16())
}

fun parseStatus(bytes: ByteArray): StatusPacket? {
    if (bytes.size < STATUS_BYTES || bytes[0].toInt() != PROTOCOL_VERSION) return null
    val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    b.get()
    val stateFlags = b.get().toInt() and 0xFF
    val tempCenti = b.short.toInt()
    val humidityCenti = b.u16()
    val pressurePa = b.u32()
    val batteryMv = b.u16()
    val firmwareVersion = b.u16()
    val recordCount = b.u32()
    val oldestSequence = b.u32()
    val newestSequence = b.u32()
    val unixTime = b.u32()
    val secondsToNextSample = b.u16()
    val advSecondsRemaining = b.u16()
    val errorBits = b.u32()
    val samplingIntervalS = b.u16()
    val marks = b.u16()
    val deviceLo = b.u32()
    val deviceHi = b.u32()
    val eraseState = b.u16()
    val sampleUnix = b.u32()
    return StatusPacket(
        stateFlags = stateFlags,
        tempCenti = tempCenti,
        humidityCenti = humidityCenti,
        pressurePa = pressurePa,
        batteryMv = batteryMv,
        firmwareVersion = firmwareVersion,
        recordCount = recordCount,
        oldestSequence = oldestSequence,
        newestSequence = newestSequence,
        unixTime = unixTime,
        secondsToNextSample = secondsToNextSample,
        advSecondsRemaining = advSecondsRemaining,
        errorBits = errorBits,
        samplingIntervalS = samplingIntervalS,
        charging = marks and STATUS_MARK_CHARGING != 0,
        sampleUnix = sampleUnix,
        sampleTimeValid = marks and STATUS_MARK_SAMPLE_TIME != 0 && sampleUnix > 0,
        deviceLo = deviceLo,
        deviceHi = deviceHi,
        eraseState = eraseState,
    )
}

fun encodeConfig(cfg: LoggerConfig): ByteArray {
    val out = ByteArray(CONFIG_BYTES)
    val b = ByteBuffer.wrap(out).order(ByteOrder.LITTLE_ENDIAN)
    b.putShort(cfg.samplingIntervalS.toShort())
    b.putShort(cfg.advDurationS.toShort())
    b.putShort(cfg.advIntervalMs.toShort())
    b.putShort(cfg.settlingMs.toShort())
    val name = cfg.name.toByteArray(StandardCharsets.UTF_8).copyOf(16)
    b.put(name)
    b.putShort(cfg.radioWakeupMin.toShort())
    return out
}

fun parseConfig(bytes: ByteArray): LoggerConfig {
    val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    val interval = b.u16()
    val duration = b.u16()
    val adv = b.u16()
    val settle = b.u16()
    val nameBytes = ByteArray(16)
    b.get(nameBytes)
    val name = String(nameBytes, StandardCharsets.UTF_8).trim { it == '\u0000' || it.isISOControl() }
    val wakeup = if (b.remaining() >= 2) {
        val stored = b.u16()
        if (stored == 0) 5 else stored
    } else {
        5
    }
    return LoggerConfig(interval, duration, adv, settle, name, wakeup)
}

fun encodeRequest(opcode: Int, maxRecords: Int, sequence: Long): ByteArray {
    val out = ByteArray(REQUEST_BYTES)
    val b = ByteBuffer.wrap(out).order(ByteOrder.LITTLE_ENDIAN)
    b.put(opcode.toByte())
    b.put(0)
    b.putShort(maxRecords.toShort())
    b.putInt(sequence.toInt())
    return out
}

fun encodeClock(unixUtc: Long): ByteArray {
    val out = ByteArray(CLOCK_BYTES)
    val b = ByteBuffer.wrap(out).order(ByteOrder.LITTLE_ENDIAN)
    b.putInt(unixUtc.toInt())
    b.putShort(1)
    b.putShort(0)
    return out
}

fun parseStream(bytes: ByteArray): StreamEvent? {
    if (bytes.isEmpty()) return null
    val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    return when (b.get().toInt() and 0xFF) {
        BATCH_DATA -> {
            val count = b.get().toInt() and 0xFF
            if (bytes.size < 4 + count * RECORD_BYTES) return null
            val rows = (0 until count).map { parseRecord(bytes, 4 + it * RECORD_BYTES) }
            StreamEvent.Records(rows)
        }
        BATCH_GAP -> {
            if (bytes.size < 12) return null
            b.get(); b.short
            StreamEvent.Gap(b.u32(), b.u32())
        }
        BATCH_DONE -> {
            if (bytes.size < 8) return null
            b.get()
            val sent = b.short.toInt() and 0xFFFF
            StreamEvent.Done(sent, b.u32())
        }
        else -> null
    }
}

fun parseLive(bytes: ByteArray): LiveReading? {
    if (bytes.size < LIVE_BYTES || bytes[0].toInt() and 0xFF != BATCH_LIVE) return null
    val b = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN)
    b.get()
    b.get()
    val flags = b.u16()
    val temp = b.short.toInt()
    val humidity = b.u16()
    val pressure = b.u32()
    return LiveReading(
        deviceMillis = b.u32(),
        tempCenti = temp,
        humidityCenti = humidity,
        pressurePa = pressure,
        flags = flags,
    )
}

fun centiToCelsius(centi: Int): Double = centi / 100.0

fun pascalsToHpa(pa: Long): Double = pa / 100.0

/** Piecewise LiPo open-circuit estimate. Labeled as an estimate in the UI. */
fun estimateBatteryPercent(mv: Int): Int {
    if (mv <= 0 || mv < 2500) return 0
    val table = listOf(
        4200 to 100, 4100 to 90, 4000 to 75, 3900 to 55,
        3800 to 40, 3700 to 25, 3500 to 10, 3300 to 3, 3000 to 0,
    )
    if (mv >= table.first().first) return 100
    if (mv <= table.last().first) return 0
    for (i in 0 until table.size - 1) {
        val (hiMv, hiPct) = table[i]
        val (loMv, loPct) = table[i + 1]
        if (mv <= hiMv && mv >= loMv) {
            val span = (hiMv - loMv).toDouble()
            val t = (hiMv - mv) / span
            return (hiPct + (loPct - hiPct) * t).toInt().coerceIn(0, 100)
        }
    }
    return 0
}
