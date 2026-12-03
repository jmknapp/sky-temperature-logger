package com.skytemp.screen

import android.app.Application
import android.net.Uri
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import androidx.room.withTransaction
import kotlinx.coroutines.Job
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.flatMapLatest
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.format.DateTimeFormatter

enum class HistoryWindow { Day, Week, Month, Custom }

class ScreenViewModel(app: Application) : AndroidViewModel(app) {
    private val db = ScreenDatabase.open(app)
    val ble = ScreenBleClient(app)

    val latest = db.dao().observeLatest().stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), null)
    val storedCount = db.dao().observeCount().stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), 0)
    val gaps = db.dao().observeGaps().stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), emptyList())

    val window = MutableStateFlow(HistoryWindow.Day)
    val customStart = MutableStateFlow("")
    val customEnd = MutableStateFlow("")
    private val customRange = MutableStateFlow(0L to 0L)

    val history = combine(window, customRange) { selected, range ->
        when (selected) {
            HistoryWindow.Day -> HistoryQuery(live = true, spanSeconds = 86_400)
            HistoryWindow.Week -> HistoryQuery(live = true, spanSeconds = 7 * 86_400)
            HistoryWindow.Month -> HistoryQuery(live = true, spanSeconds = 30 * 86_400)
            HistoryWindow.Custom -> HistoryQuery(start = range.first, end = range.second)
        }
    }.flatMapLatest { query ->
        db.dao().observeWindow(
            live = if (query.live) 1 else 0,
            spanSeconds = query.spanSeconds,
            start = query.start,
            end = query.end,
        )
    }.stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), emptyList())

    val exportMessage = MutableStateFlow("")
    val eraseMessage = MutableStateFlow("")
    val erasing = MutableStateFlow(false)
    val liveTrace = MutableStateFlow<List<LivePlot>>(emptyList())
    val liveReading = MutableStateFlow<LiveReading?>(null)
    val liveMessage = MutableStateFlow("")
    val liveOriginMs = MutableStateFlow(0L)
    private var liveJob: Job? = null
    private var liveGeneration = 0

    init {
        viewModelScope.launch { recalibrateAll() }
    }

    fun selectWindow(next: HistoryWindow) {
        window.value = next
    }

    fun applyCustomRange() {
        val zone = ZoneId.systemDefault()
        val start = runCatching { LocalDate.parse(customStart.value) }.getOrNull() ?: return
        val end = runCatching { LocalDate.parse(customEnd.value) }.getOrNull() ?: return
        val from = start.atStartOfDay(zone).toEpochSecond()
        val to = end.plusDays(1).atStartOfDay(zone).toEpochSecond() - 1
        customRange.value = from to to
        window.value = HistoryWindow.Custom
    }

    fun connect(address: String) {
        viewModelScope.launch { ble.connect(address) }
    }

    fun startLive() {
        val generation = ++liveGeneration
        liveJob?.cancel()
        liveOriginMs.value = System.currentTimeMillis()
        liveTrace.value = emptyList()
        liveReading.value = null
        liveMessage.value = ""
        var lastDeviceMs = -1L
        liveJob = viewModelScope.launch {
            launch {
                ble.liveReadings.collect { reading ->
                    if (generation != liveGeneration) return@collect
                    if (reading.deviceMillis == lastDeviceMs) return@collect
                    lastDeviceMs = reading.deviceMillis
                    liveReading.value = reading
                    if (reading.flags and FLAG_TEMP_INVALID != 0) return@collect
                    val x = (System.currentTimeMillis() - liveOriginMs.value) / 1000f
                    liveTrace.value = appendLive(liveTrace.value, LivePlot(x, reading.tempCenti / 100f), x)
                }
            }
            launch {
                combine(ble.link, ble.progress) { link, progress -> link to progress.busy }
                    .collect { (link, busy) ->
                        if (generation != liveGeneration) return@collect
                        if (busy) {
                            liveMessage.value = "Sync is running. Sampling starts when it finishes."
                            return@collect
                        }
                        if (link != LinkState.Ready) {
                            liveMessage.value = if (link == LinkState.Connecting || link == LinkState.Bonding) {
                                "Connecting"
                            } else {
                                "Connect to the logger to sample the air"
                            }
                            return@collect
                        }
                        liveMessage.value = if (ble.startLive()) "" else "The logger did not start live sampling"
                    }
            }
        }
    }

    fun stopLive() {
        if (liveJob == null) return
        liveGeneration++
        val job = liveJob
        liveJob = null
        viewModelScope.launch {
            job?.cancel()
            job?.join()
            ble.stopLive()
        }
    }

    fun sync() {
        viewModelScope.launch {
            val id = ble.status.value ?: run {
                ble.progress.value = TransferProgress(message = "Connect during an advertising window first")
                return@launch
            }
            val clockOk = ble.writeClock(System.currentTimeMillis() / 1000)
            if (!clockOk) {
                ble.progress.value = TransferProgress(message = "Clock write failed. The link may have dropped.")
                return@launch
            }
            kotlinx.coroutines.delay(400)
            val start = db.dao().nextSequence(id.deviceLo, id.deviceHi)
            var inserted = 0
            var duplicates = 0
            ble.download(start) { event ->
                when (event) {
                    is StreamEvent.Records -> {
                        val now = System.currentTimeMillis()
                        val rows = event.rows.map {
                            Observation(
                                deviceLo = id.deviceLo,
                                deviceHi = id.deviceHi,
                                sequence = it.sequence,
                                rawTimestamp = it.timestampUtc,
                                timestampUtc = it.timestampUtc,
                                tempCenti = it.tempCenti,
                                humidityCenti = it.humidityCenti,
                                pressurePa = it.pressurePa,
                                batteryMv = it.batteryMv,
                                flags = it.flags,
                                receivedAt = now,
                            )
                        }
                        val ids = db.dao().insertObservations(rows)
                        val fresh = ids.count { it != -1L }
                        inserted += fresh
                        duplicates += rows.size - fresh
                    }
                    is StreamEvent.Gap -> db.dao().insertGap(
                        GapRow(
                            deviceLo = id.deviceLo,
                            deviceHi = id.deviceHi,
                            firstSequence = event.first,
                            lastSequence = event.last,
                            detectedAt = System.currentTimeMillis(),
                        ),
                    )
                    is StreamEvent.Done -> Unit
                }
            }
            applyCalibration(id.deviceLo, id.deviceHi)
            if (duplicates > 0) ble.noteDuplicates(duplicates)
            if (inserted > 0 || duplicates > 0) {
                val current = ble.progress.value
                ble.progress.value = current.copy(
                    inserted = inserted,
                    duplicates = duplicates,
                    message = current.message + " New rows $inserted, already stored $duplicates.",
                )
            }
        }
    }

    fun saveConfig(cfg: LoggerConfig) {
        viewModelScope.launch { ble.writeConfig(cfg) }
    }

    fun eraseStoredRecords() {
        if (erasing.value) return
        erasing.value = true
        viewModelScope.launch {
            eraseMessage.value = "Erasing the logger. This takes a little while."
            val error = ble.eraseLog()
            if (error == null) {
                db.withTransaction {
                    db.dao().deleteAllObservations()
                    db.dao().deleteAllGaps()
                }
                eraseMessage.value = "Erased the samples on the logger and the copies on this phone. Settings were kept."
            } else {
                eraseMessage.value = error
            }
            erasing.value = false
        }
    }

    fun syncClock() {
        viewModelScope.launch {
            val unix = System.currentTimeMillis() / 1000
            val ok = ble.writeClock(unix)
            ble.message.value = if (ok) "Clock written" else "Clock write failed"
        }
    }

    fun writeCsv(uri: Uri) {
        viewModelScope.launch {
            val rows = db.dao().all()
            val text = buildString {
                append("timestamp_utc,sequence,temp_c,humidity_pct,pressure_hpa,battery_mv,charging,flags\n")
                for (row in rows) {
                    val event = row.flags and (FLAG_REBOOT or FLAG_CLOCK_SYNC) != 0
                    val stamp = if (row.timestampUtc > 0) {
                        DateTimeFormatter.ISO_INSTANT.format(Instant.ofEpochSecond(row.timestampUtc))
                    } else {
                        ""
                    }
                    append(stamp)
                    append(',')
                    append(row.sequence)
                    append(',')
                    append(if (event || row.flags and FLAG_TEMP_INVALID != 0) "" else formatCenti(row.tempCenti))
                    append(',')
                    append(if (event || row.flags and FLAG_HUMIDITY_INVALID != 0) "" else formatCenti(row.humidityCenti))
                    append(',')
                    append(if (event || row.flags and FLAG_PRESSURE_INVALID != 0) "" else formatHpa(row.pressurePa))
                    append(',')
                    append(if (event) "" else row.batteryMv.toString())
                    append(',')
                    append(if (event) "" else if (row.flags and FLAG_CHARGING != 0) "1" else "0")
                    append(',')
                    append(row.flags)
                    append('\n')
                }
            }
            getApplication<Application>().contentResolver.openOutputStream(uri)?.use {
                it.write(text.toByteArray(Charsets.UTF_8))
            }
            exportMessage.value = "Wrote ${rows.size} rows"
        }
    }

    private fun formatCenti(centi: Int): String = String.format(java.util.Locale.US, "%.2f", centi / 100.0)

    private fun formatHpa(pa: Long): String = String.format(java.util.Locale.US, "%.2f", pa / 100.0)

    private fun Observation.toCalSample() = CalSample(sequence, rawTimestamp, flags, tempCenti, humidityCenti, batteryMv)

    private suspend fun recalibrateAll() {
        for (device in db.dao().devices()) applyCalibration(device.deviceLo, device.deviceHi)
    }

    private suspend fun applyCalibration(lo: Long, hi: Long) {
        val rows = db.dao().forDevice(lo, hi)
        val times = calibrateTimestamps(rows.map { it.toCalSample() })
        db.withTransaction {
            for (row in rows) {
                val utc = times[row.sequence] ?: 0L
                if (utc != row.timestampUtc) db.dao().setTimestamp(row.id, utc)
            }
        }
    }
}

private data class HistoryQuery(
    val live: Boolean = false,
    val spanSeconds: Long = 0,
    val start: Long = 0,
    val end: Long = 0,
)
