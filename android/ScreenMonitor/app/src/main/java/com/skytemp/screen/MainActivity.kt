package com.skytemp.screen

import android.Manifest
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExposedDropdownMenuBox
import androidx.compose.material3.ExposedDropdownMenuDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.MenuAnchorType
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.ui.viewinterop.AndroidView
import com.github.mikephil.charting.charts.LineChart
import com.github.mikephil.charting.components.XAxis
import com.github.mikephil.charting.components.YAxis
import com.github.mikephil.charting.data.Entry
import com.github.mikephil.charting.data.LineData
import com.github.mikephil.charting.data.LineDataSet
import com.github.mikephil.charting.formatter.ValueFormatter
import com.github.mikephil.charting.renderer.LineChartRenderer
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Locale
import kotlinx.coroutines.delay
import kotlinx.coroutines.isActive

class MainActivity : ComponentActivity() {
    private val model: ScreenViewModel by viewModels()
    private val permissions = registerForActivityResult(
        ActivityResultContracts.RequestMultiplePermissions(),
    ) { granted ->
        if (granted.values.all { it }) model.ble.startScan()
        else model.ble.message.value = "Bluetooth permission is required to find the logger"
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            MaterialTheme(colorScheme = lightColorScheme()) {
                ScreenShell(
                    model = model,
                    onScan = {
                        permissions.launch(
                            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT),
                        )
                    },
                )
            }
        }
    }
}

private enum class Tab(val label: String) { Discover("Discover"), Dashboard("Now"), History("History"), Sync("Sync"), Settings("Settings") }

@Composable
private fun ScreenShell(model: ScreenViewModel, onScan: () -> Unit) {
    var tab by remember { mutableStateOf(Tab.Discover) }
    var live by remember { mutableStateOf(false) }
    if (live) {
        LiveScreen(model) { live = false }
        return
    }
    Scaffold(
        bottomBar = {
            NavigationBar {
                Tab.entries.forEach { item ->
                    NavigationBarItem(
                        selected = tab == item,
                        onClick = { tab = item },
                        icon = {},
                        label = { Text(item.label) },
                    )
                }
            }
        },
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding).padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            when (tab) {
                Tab.Discover -> DiscoverScreen(model, onScan)
                Tab.Dashboard -> DashboardScreen(model) { live = true }
                Tab.History -> HistoryScreen(model)
                Tab.Sync -> SyncScreen(model)
                Tab.Settings -> SettingsScreen(model)
            }
        }
    }
}

@Composable
private fun ColumnScope.DiscoverScreen(model: ScreenViewModel, onScan: () -> Unit) {
    val devices by model.ble.devices.collectAsState()
    val link by model.ble.link.collectAsState()
    val message by model.ble.message.collectAsState()
    Text("Find logger", style = MaterialTheme.typography.titleLarge)
    Text(message.ifBlank { "The radio is off most of the time. Shake the logger, then scan. It advertises as ScreenLog." })
    Text("Link: $link")
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        Button(onClick = onScan) { Text("Scan") }
        Button(onClick = { model.ble.stopScan() }) { Text("Stop") }
        Button(onClick = { model.ble.disconnect() }) { Text("Disconnect") }
    }
    LazyColumn(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        items(devices, key = { it.address }) { device ->
            Button(
                onClick = { model.connect(device.address) },
                enabled = link != LinkState.Connecting,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("${device.name}  ${device.rssi} dBm  ${device.address}")
            }
        }
    }
}

@Composable
private fun DashboardScreen(model: ScreenViewModel, onLive: () -> Unit) {
    val status by model.ble.status.collectAsState()
    val latest by model.latest.collectAsState()
    val link by model.ble.link.collectAsState()
    val rssi by model.ble.rssi.collectAsState()
    Text("Latest sample", style = MaterialTheme.typography.titleLarge)
    Button(onClick = onLive, modifier = Modifier.fillMaxWidth()) { Text("Go LIVE") }
    val live = status
    val temp = live?.tempCenti ?: latest?.tempCenti
    val humidity = live?.humidityCenti ?: latest?.humidityCenti
    val pressure = live?.pressurePa ?: latest?.pressurePa
    val flags = when {
        live != null && live.stateFlags and (1 shl 3) != 0 ->
            FLAG_TEMP_INVALID or FLAG_HUMIDITY_INVALID or FLAG_PRESSURE_INVALID
        live != null -> 0
        else -> latest?.flags ?: 0
    }
    val bat = status?.batteryMv ?: latest?.batteryMv ?: 0
    val charging = status?.charging ?: ((latest?.flags ?: 0) and FLAG_CHARGING != 0)
    Text(sampleTimeLine(live, latest))
    Text(radioLine(link, live?.stateFlags ?: 0, rssi))
    Text(measureLine("Temperature", temp, flags, FLAG_TEMP_INVALID, "°C"))
    Text(measureLine("Humidity", humidity, flags, FLAG_HUMIDITY_INVALID, "%"))
    Text(pressureLine(pressure, flags))
    Text("Station pressure, not reduced to sea level.")
    Text("Battery ${bat} mV, estimate ${estimateBatteryPercent(bat)}%, ${if (charging) "charging" else "not charging"}")
    Text("Voltage is scaled so a fully charged cell reads 4.20 V. The percent is still an estimate.")
    val seq = status?.newestSequence ?: latest?.sequence
    Text("Newest sequence ${seq ?: "—"}")
    status?.let {
        val whenText = if (it.unixTime == 0L) "clock unset" else localTime(it.unixTime)
        Text("Device time $whenText")
        Text("Next sample in ${it.secondsToNextSample} s, advertising ${it.advSecondsRemaining} s")
        Text("Stored on device ${it.recordCount}, interval ${it.samplingIntervalS} s")
        if (it.stateFlags and (1 shl 7) != 0) Text("No battery detected. USB bench readings are expected.")
        if (it.stateFlags and (1 shl 3) != 0) Text("Sensor fault.")
    }
}

@Composable
private fun LiveScreen(model: ScreenViewModel, onStop: () -> Unit) {
    val points by model.liveTrace.collectAsState()
    val latest by model.liveReading.collectAsState()
    val message by model.liveMessage.collectAsState()
    val origin by model.liveOriginMs.collectAsState()
    DisposableEffect(Unit) {
        model.startLive()
        onDispose { model.stopLive() }
    }
    Scaffold { padding ->
        Column(
            Modifier.fillMaxSize().padding(padding).padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text("Live air", style = MaterialTheme.typography.titleLarge)
            Text(liveReadout(latest), style = MaterialTheme.typography.headlineSmall)
            Text("Last 5 minutes of temperature. A reading about every 5 seconds. These points are not stored.")
            LiveTempChart(points, origin, Modifier.fillMaxWidth().weight(1f))
            if (message.isNotBlank()) Text(message)
            Button(onClick = onStop, modifier = Modifier.fillMaxWidth()) { Text("STOP") }
        }
    }
}

@Composable
private fun LiveTempChart(points: List<LivePlot>, originMs: Long, modifier: Modifier) {
    val pointsNow = rememberUpdatedState(points)
    val originNow = rememberUpdatedState(originMs)
    val chartRef = remember { arrayOfNulls<LineChart>(1) }
    val axisFormat = remember { LiveTimeFormatter() }
    AndroidView(
        modifier = modifier,
        factory = { ctx ->
            LineChart(ctx).apply {
                description.isEnabled = false
                legend.isEnabled = false
                axisRight.isEnabled = false
                setTouchEnabled(false)
                setScaleEnabled(false)
                setAutoScaleMinMaxEnabled(false)
                xAxis.position = XAxis.XAxisPosition.BOTTOM
                xAxis.granularity = 30f
                xAxis.setLabelCount(4, false)
                xAxis.valueFormatter = axisFormat
                axisLeft.spaceTop = 0f
                axisLeft.spaceBottom = 0f
                axisLeft.valueFormatter = object : ValueFormatter() {
                    override fun getFormattedValue(value: Float): String =
                        String.format(Locale.US, "%.1f", value)
                }
                setNoDataText("Waiting for samples")
                setExtraOffsets(4f, 8f, 12f, 4f)
                chartRef[0] = this
            }
        },
        update = { chart ->
            val rows = pointsNow.value
            val color = android.graphics.Color.rgb(30, 90, 160)
            val entries = if (rows.isEmpty()) {
                val x = if (originNow.value == 0L) 0f else (System.currentTimeMillis() - originNow.value) / 1000f
                listOf(Entry(x, 0f))
            } else {
                rows.map { Entry(it.xSec, it.celsius) }
            }
            val set = LineDataSet(entries, "").apply {
                this.color = if (rows.isEmpty()) android.graphics.Color.TRANSPARENT else color
                setCircleColor(color)
                axisDependency = YAxis.AxisDependency.LEFT
                lineWidth = 2f
                circleRadius = 3f
                setDrawCircles(rows.isNotEmpty() && rows.size < 40)
                setDrawValues(false)
            }
            chart.data = LineData(set)
            applyLiveWindow(chart, axisFormat, originNow.value, rows)
            chart.invalidate()
        },
    )
    LaunchedEffect(Unit) {
        while (isActive) {
            delay(100)
            val chart = chartRef[0] ?: continue
            applyLiveWindow(chart, axisFormat, originNow.value, pointsNow.value)
            chart.invalidate()
        }
    }
}

private fun applyLiveWindow(chart: LineChart, axisFormat: LiveTimeFormatter, originMs: Long, points: List<LivePlot>) {
    if (originMs == 0L) return
    axisFormat.originMs = originMs
    val now = (System.currentTimeMillis() - originMs) / 1000f
    val start = now - LIVE_WINDOW_SEC
    chart.xAxis.axisMinimum = start
    chart.xAxis.axisMaximum = now
    val visible = points.filter { it.xSec in start..now }
    val range = liveYRange(visible.map { it.celsius })
    if (range == null) {
        chart.axisLeft.axisMinimum = 0f
        chart.axisLeft.axisMaximum = 40f
        return
    }
    chart.axisLeft.axisMinimum = range.first
    chart.axisLeft.axisMaximum = range.second
}

private class LiveTimeFormatter : ValueFormatter() {
    var originMs: Long = 0L
    private val fmt = DateTimeFormatter.ofPattern("HH:mm:ss").withZone(ZoneId.systemDefault())

    override fun getFormattedValue(value: Float): String {
        if (originMs == 0L) return ""
        val ms = originMs + (value * 1000f).toLong()
        return fmt.format(Instant.ofEpochMilli(ms))
    }
}

private fun liveReadout(reading: LiveReading?): String {
    if (reading == null) return "Waiting for a sample"
    val temp = measureLine("Temperature", reading.tempCenti, reading.flags, FLAG_TEMP_INVALID, "°C")
    val humidity = measureLine("Humidity", reading.humidityCenti, reading.flags, FLAG_HUMIDITY_INVALID, "%")
    val pressure = pressureLine(reading.pressurePa, reading.flags)
    return "$temp\n$humidity\n$pressure"
}

@Composable
private fun ColumnScope.HistoryScreen(model: ScreenViewModel) {
    val rows by model.history.collectAsState()
    val window by model.window.collectAsState()
    val exportNote by model.exportMessage.collectAsState()
    val status by model.ble.status.collectAsState()
    var startText by remember { mutableStateOf("") }
    var endText by remember { mutableStateOf("") }
    val export = androidx.activity.compose.rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument("text/csv"),
    ) { uri -> if (uri != null) model.writeCsv(uri) }
    var chart by remember { mutableStateOf(HistoryChart.Temperature) }
    Text("History", style = MaterialTheme.typography.titleLarge)
    ChartMenu(chart) { chart = it }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        FilterChip(window == HistoryWindow.Day, { model.selectWindow(HistoryWindow.Day) }, label = { Text("24 h") })
        FilterChip(window == HistoryWindow.Week, { model.selectWindow(HistoryWindow.Week) }, label = { Text("7 d") })
        FilterChip(window == HistoryWindow.Month, { model.selectWindow(HistoryWindow.Month) }, label = { Text("30 d") })
    }
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        OutlinedTextField(startText, { startText = it }, label = { Text("Start yyyy-MM-dd") }, modifier = Modifier.weight(1f))
        OutlinedTextField(endText, { endText = it }, label = { Text("End yyyy-MM-dd") }, modifier = Modifier.weight(1f))
    }
    Button(onClick = {
        model.customStart.value = startText
        model.customEnd.value = endText
        model.applyCustomRange()
    }) { Text("Apply range") }
    val interval = status?.samplingIntervalS ?: 60
    ScreenChart(rows, interval, chart, Modifier.fillMaxWidth().weight(1f).padding(vertical = 8.dp))
    val chartNote = when (chart) {
        HistoryChart.Temperature -> "Air temperature, in °C."
        HistoryChart.Humidity -> "Relative humidity, in percent."
        HistoryChart.Pressure -> "Station pressure, in hPa. It is not reduced to sea level."
        HistoryChart.Battery -> "Battery voltage, in volts. Green bands are samples taken while the charger was on."
    }
    Text("${rows.size} timed samples in this window. Times are local. $chartNote A clock set from the phone places earlier rows and stretches the span since the previous set.")
    Button(onClick = { export.launch("screen-logger.csv") }) { Text("Export CSV") }
    if (exportNote.isNotBlank()) Text(exportNote)
}

private enum class HistoryChart(val label: String) {
    Temperature("Temperature"),
    Humidity("Humidity"),
    Pressure("Pressure"),
    Battery("Battery"),
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ChartMenu(selected: HistoryChart, onSelect: (HistoryChart) -> Unit) {
    var expanded by remember { mutableStateOf(false) }
    ExposedDropdownMenuBox(expanded = expanded, onExpandedChange = { expanded = it }) {
        OutlinedTextField(
            value = selected.label,
            onValueChange = {},
            readOnly = true,
            label = { Text("Chart") },
            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(expanded) },
            modifier = Modifier.menuAnchor(MenuAnchorType.PrimaryNotEditable).fillMaxWidth(),
        )
        ExposedDropdownMenu(expanded = expanded, onDismissRequest = { expanded = false }) {
            HistoryChart.entries.forEach { item ->
                DropdownMenuItem(
                    text = { Text(item.label) },
                    onClick = {
                        onSelect(item)
                        expanded = false
                    },
                )
            }
        }
    }
}

@Composable
private fun ScreenChart(rows: List<Observation>, intervalS: Int, mode: HistoryChart, modifier: Modifier) {
    key(mode) {
        AndroidView(
            modifier = modifier,
            factory = { ctx ->
                LineChart(ctx).apply {
                    description.isEnabled = false
                    axisRight.isEnabled = false
                    xAxis.position = XAxis.XAxisPosition.BOTTOM
                    renderer = ChargingBandRenderer(this)
                    setNoDataText(
                        when (mode) {
                            HistoryChart.Battery -> "No battery readings in this window"
                            HistoryChart.Humidity -> "No humidity readings in this window"
                            HistoryChart.Pressure -> "No pressure readings in this window"
                            HistoryChart.Temperature -> "No timed samples in this window"
                        },
                    )
                }
            },
            update = { chart ->
                chart.axisRight.isEnabled = false
                val bands = chart.renderer as ChargingBandRenderer
                if (rows.isEmpty()) {
                    bands.spans = emptyList()
                    chart.clear()
                    return@AndroidView
                }
                val origin = rows.first().timestampUtc
                val sets = when (mode) {
                    HistoryChart.Temperature -> {
                        bands.spans = emptyList()
                        chart.axisLeft.valueFormatter = oneDecimal
                        segmented(rows, origin, intervalS, "Temperature °C", android.graphics.Color.rgb(30, 90, 160), {
                            it.flags and FLAG_TEMP_INVALID == 0
                        }) { it.tempCenti / 100f }
                    }
                    HistoryChart.Humidity -> {
                        bands.spans = emptyList()
                        chart.axisLeft.valueFormatter = oneDecimal
                        segmented(rows, origin, intervalS, "Humidity %", android.graphics.Color.rgb(30, 130, 150), {
                            it.flags and FLAG_HUMIDITY_INVALID == 0
                        }) { it.humidityCenti / 100f }
                    }
                    HistoryChart.Pressure -> {
                        bands.spans = emptyList()
                        chart.axisLeft.valueFormatter = twoDecimal
                        segmented(rows, origin, intervalS, "Pressure hPa", android.graphics.Color.rgb(90, 50, 140), {
                            it.flags and FLAG_PRESSURE_INVALID == 0 && it.pressurePa > 0
                        }) { it.pressurePa / 100f }
                    }
                    HistoryChart.Battery -> {
                        bands.spans = chargingSpans(rows, origin, intervalS)
                        chart.axisLeft.valueFormatter = twoDecimal
                        segmented(rows, origin, intervalS, "Battery V", android.graphics.Color.rgb(30, 130, 70), {
                            it.flags and FLAG_NO_BATTERY == 0 && it.batteryMv >= 2500
                        }) { it.batteryMv / 1000f }
                    }
                }
                if (sets.isEmpty()) {
                    bands.spans = emptyList()
                    chart.clear()
                    return@AndroidView
                }
                chart.xAxis.valueFormatter = object : ValueFormatter() {
                    override fun getFormattedValue(value: Float): String {
                        val unix = origin + (value * 60f).toLong()
                        return localTime(unix)
                    }
                }
                chart.data = LineData(sets)
                chart.notifyDataSetChanged()
                chart.postInvalidate()
            },
        )
    }
}

private val oneDecimal = object : ValueFormatter() {
    override fun getFormattedValue(value: Float): String = String.format(Locale.US, "%.1f", value)
}

private val twoDecimal = object : ValueFormatter() {
    override fun getFormattedValue(value: Float): String = String.format(Locale.US, "%.2f", value)
}

private class ChargingBandRenderer(chart: LineChart) : LineChartRenderer(chart, chart.animator, chart.viewPortHandler) {
    var spans: List<Pair<Float, Float>> = emptyList()
    private val band = android.graphics.Paint().apply {
        color = android.graphics.Color.argb(80, 70, 170, 90)
        style = android.graphics.Paint.Style.FILL
    }

    override fun drawData(c: android.graphics.Canvas) {
        val content = mViewPortHandler.contentRect
        val transformer = mChart.getTransformer(YAxis.AxisDependency.LEFT)
        for ((start, end) in spans) {
            val pts = floatArrayOf(start, 0f, end, 0f)
            transformer.pointValuesToPixel(pts)
            val left = pts[0].coerceIn(content.left, content.right)
            val right = pts[2].coerceIn(content.left, content.right)
            if (right > left) c.drawRect(left, content.top, right, content.bottom, band)
        }
        super.drawData(c)
    }
}

@Composable
private fun SyncScreen(model: ScreenViewModel) {
    val progress by model.ble.progress.collectAsState()
    val count by model.storedCount.collectAsState()
    val gaps by model.gaps.collectAsState()
    Text("Sync", style = MaterialTheme.typography.titleLarge)
    Text("Manual only. Open this screen while the logger is connected, then tap Sync. It resumes at the next sequence this phone does not have. A finished sync turns the radio off when the logger is on a battery. On USB the link stays up.")
    Button(onClick = { model.sync() }, enabled = !progress.busy) { Text(if (progress.busy) "Syncing" else "Sync") }
    Text(progress.message)
    Text("Phone store: $count rows. This pass inserted ${progress.inserted}, skipped ${progress.duplicates} duplicates, saw ${progress.gaps} gaps.")
    gaps.forEach { gap ->
        Text("Missing ${gap.firstSequence}–${gap.lastSequence}. Those samples were overwritten or failed their check.")
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ColumnScope.SettingsScreen(model: ScreenViewModel) {
    val cfg by model.ble.config.collectAsState()
    val message by model.ble.message.collectAsState()
    var interval by remember(cfg) { mutableStateOf(cfg?.samplingIntervalS?.toString() ?: "60") }
    var duration by remember(cfg) { mutableStateOf(cfg?.advDurationS?.toString() ?: "30") }
    var adv by remember(cfg) { mutableStateOf(cfg?.advIntervalMs?.toString() ?: "250") }
    var settle by remember(cfg) { mutableStateOf(cfg?.settlingMs?.toString() ?: "100") }
    var wakeup by remember(cfg) { mutableStateOf(cfg?.radioWakeupMin?.toString() ?: "5") }
    var name by remember(cfg) { mutableStateOf(cfg?.name ?: "ScreenLog") }
    var confirmingErase by remember { mutableStateOf(false) }
    var eraseConfirm by remember { mutableStateOf("") }
    val eraseMessage by model.eraseMessage.collectAsState()
    val erasing by model.erasing.collectAsState()
    val scroll = rememberScrollState()
    LaunchedEffect(confirmingErase) {
        if (!confirmingErase) return@LaunchedEffect
        withFrameNanos { }
        withFrameNanos { }
        scroll.animateScrollTo(scroll.maxValue)
    }
    Column(
        Modifier.weight(1f).imePadding().verticalScroll(scroll),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("Settings", style = MaterialTheme.typography.titleLarge)
        Text("The logger clamps out-of-range values. A later read shows what it kept.")
        OutlinedTextField(interval, { interval = it }, label = { Text("Sample interval, seconds (30–3600)") })
        Text("The gap between stored samples. Below 3.0 V the gap stays 900 s and the radio stays off.")
        OutlinedTextField(wakeup, { wakeup = it }, label = { Text("Wake radio every, minutes (5–1440)") })
        OutlinedTextField(duration, { duration = it }, label = { Text("Advertise for, seconds (5–120)") })
        OutlinedTextField(adv, { adv = it }, label = { Text("Advertise every, ms (100–1000)") })
        OutlinedTextField(settle, { settle = it }, label = { Text("Measurement wait, ms (50–500)") })
        Text("How long the logger waits for the BME280 to finish one reading.")
        OutlinedTextField(name, { name = it }, label = { Text("Name, 15 characters") })
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = {
                model.saveConfig(
                    LoggerConfig(
                        samplingIntervalS = interval.toIntOrNull() ?: 60,
                        advDurationS = duration.toIntOrNull() ?: 30,
                        advIntervalMs = adv.toIntOrNull() ?: 250,
                        settlingMs = settle.toIntOrNull() ?: 100,
                        name = name,
                        radioWakeupMin = wakeup.toIntOrNull() ?: 5,
                    ),
                )
            }) { Text("Write config") }
            Button(onClick = { model.syncClock() }) { Text("Set clock from phone") }
        }
        Text(message)
        Button(
            onClick = {
                confirmingErase = true
                eraseConfirm = ""
            },
            enabled = !erasing && !confirmingErase,
        ) { Text("Erase stored records") }
        if (confirmingErase) {
            Text("This erases every sample on the logger and the copies on this phone. The name and the other settings stay. Type yes to confirm.")
            OutlinedTextField(eraseConfirm, { eraseConfirm = it }, label = { Text("Type yes") })
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Button(
                    onClick = {
                        confirmingErase = false
                        eraseConfirm = ""
                        model.eraseStoredRecords()
                    },
                    enabled = eraseConfirm.trim() == "yes" && !erasing,
                ) { Text("Erase") }
                Button(onClick = {
                    confirmingErase = false
                    eraseConfirm = ""
                }) { Text("Cancel") }
            }
        }
        if (eraseMessage.isNotBlank()) Text(eraseMessage)
    }
}

private fun sampleTimeLine(live: StatusPacket?, latest: Observation?): String {
    val unix = when {
        live != null && live.sampleTimeValid -> live.sampleUnix
        live != null && live.unixTime > 0 && live.samplingIntervalS > 0 -> {
            val age = (live.samplingIntervalS - live.secondsToNextSample).coerceIn(0, live.samplingIntervalS)
            live.unixTime - age
        }
        live != null && latest != null && latest.sequence == live.newestSequence &&
            latest.flags and FLAG_TIME_VALID != 0 && latest.timestampUtc > 0 -> latest.timestampUtc
        live != null && live.unixTime > 0 -> live.unixTime
        live != null -> return "Sample time clock unset"
        latest != null && latest.flags and FLAG_TIME_VALID != 0 && latest.timestampUtc > 0 -> latest.timestampUtc
        else -> return "Sample time —"
    }
    return "Sample time ${sampleStamp(unix)}"
}

private fun radioLine(link: LinkState, stateFlags: Int, rssi: Int?): String {
    val connected = link == LinkState.Ready || stateFlags and (1 shl 1) != 0
    val active = stateFlags and 1 != 0 || link == LinkState.Scanning
    val text = when {
        link == LinkState.Connecting || link == LinkState.Bonding -> "Bluetooth connecting"
        connected -> "Bluetooth connected"
        active -> "Bluetooth active"
        else -> "Bluetooth off"
    }
    return if (connected && rssi != null) "$text, $rssi dBm" else text
}

private fun sampleStamp(unix: Long): String {
    val fmt = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss").withZone(ZoneId.systemDefault())
    return fmt.format(Instant.ofEpochSecond(unix))
}

private fun measureLine(label: String, centi: Int?, flags: Int, invalidBit: Int, unit: String): String {
    if (centi == null) return "$label —"
    if (flags and invalidBit != 0 && centi == 0) return "$label not a measurement"
    val suffix = if (flags and invalidBit != 0) " (flagged)" else ""
    return "$label ${String.format(Locale.US, "%.2f", centi / 100.0)} $unit$suffix"
}

private fun pressureLine(pa: Long?, flags: Int): String {
    if (pa == null) return "Pressure —"
    if (flags and FLAG_PRESSURE_INVALID != 0 && pa == 0L) return "Pressure not a measurement"
    val suffix = if (flags and FLAG_PRESSURE_INVALID != 0) " (flagged)" else ""
    return "Pressure ${String.format(Locale.US, "%.2f", pa / 100.0)} hPa$suffix"
}

private fun localTime(unix: Long): String {
    val fmt = DateTimeFormatter.ofPattern("MM-dd HH:mm").withZone(ZoneId.systemDefault())
    return fmt.format(Instant.ofEpochSecond(unix))
}

private fun chargingSpans(rows: List<Observation>, origin: Long, intervalS: Int): List<Pair<Float, Float>> {
    val limit = (intervalS * 1.5).toLong()
    val spans = mutableListOf<Pair<Float, Float>>()
    var index = 0
    while (index < rows.size) {
        if (rows[index].flags and FLAG_CHARGING == 0) {
            index++
            continue
        }
        var cursor = index
        var endTime = rows[index].timestampUtc
        while (cursor + 1 < rows.size) {
            val next = rows[cursor + 1]
            if (next.timestampUtc - rows[cursor].timestampUtc > limit) break
            if (next.flags and FLAG_CHARGING == 0) break
            cursor++
            endTime = rows[cursor].timestampUtc
        }
        val following = cursor + 1
        val coverEnd = if (following < rows.size && rows[following].timestampUtc - endTime <= limit) {
            rows[following].timestampUtc
        } else {
            endTime + intervalS
        }
        spans += ((rows[index].timestampUtc - origin) / 60f) to ((coverEnd - origin) / 60f)
        index = cursor + 1
    }
    return spans
}

private fun segmented(
    rows: List<Observation>,
    origin: Long,
    intervalS: Int,
    label: String,
    color: Int,
    include: (Observation) -> Boolean,
    value: (Observation) -> Float,
): List<LineDataSet> {
    val valid = rows.filter(include)
    if (valid.isEmpty()) return emptyList()
    val limit = (intervalS * 1.5).toLong()
    val pieces = mutableListOf<MutableList<Entry>>()
    var current = mutableListOf<Entry>()
    var previous = valid.first().timestampUtc
    valid.forEach { row ->
        if (current.isNotEmpty() && row.timestampUtc - previous > limit) {
            pieces += current
            current = mutableListOf()
        }
        current += Entry((row.timestampUtc - origin) / 60f, value(row))
        previous = row.timestampUtc
    }
    if (current.isNotEmpty()) pieces += current
    return pieces.mapIndexed { index, entries ->
        LineDataSet(entries, if (index == 0) label else "").apply {
            this.color = color
            setCircleColor(color)
            axisDependency = YAxis.AxisDependency.LEFT
            lineWidth = 2f
            setDrawCircles(entries.size < 80)
            setDrawValues(false)
        }
    }
}
