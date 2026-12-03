package com.skytemp.screen

import android.annotation.SuppressLint
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.Build
import android.os.ParcelUuid
import kotlinx.coroutines.CompletableDeferred
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.isActive
import kotlinx.coroutines.channels.Channel
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableSharedFlow
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.withTimeoutOrNull

enum class LinkState { Idle, Scanning, Connecting, Bonding, Ready, Failed }

data class FoundDevice(val address: String, val name: String, val rssi: Int)

data class TransferProgress(
    val message: String = "Not syncing",
    val inserted: Int = 0,
    val duplicates: Int = 0,
    val gaps: Int = 0,
    val busy: Boolean = false,
)

/**
 * Foreground BLE client. The logger advertises for a short window after each
 * sample, so scanning has to be active (the name is in the scan response) and
 * the user has to tap Sync. Nothing here runs in the background.
 */
class ScreenBleClient(private val context: Context) {
    val devices = MutableStateFlow<List<FoundDevice>>(emptyList())
    val link = MutableStateFlow(LinkState.Idle)
    val status = MutableStateFlow<StatusPacket?>(null)
    val rssi = MutableStateFlow<Int?>(null)
    val config = MutableStateFlow<LoggerConfig?>(null)
    val progress = MutableStateFlow(TransferProgress())
    val message = MutableStateFlow("")
    val liveReadings = MutableSharedFlow<LiveReading>(extraBufferCapacity = 32)

    private val adapter = (context.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val ops = Mutex()
    private val connectGate = Mutex()
    private val streamPackets = Channel<ByteArray>(capacity = 32)
    private var gatt: BluetoothGatt? = null
    private var statusChar: BluetoothGattCharacteristic? = null
    private var requestChar: BluetoothGattCharacteristic? = null
    private var streamChar: BluetoothGattCharacteristic? = null
    private var configChar: BluetoothGattCharacteristic? = null
    private var clockChar: BluetoothGattCharacteristic? = null
    private var writeResult: CompletableDeferred<Boolean>? = null
    private var statusRead: CompletableDeferred<Boolean>? = null
    private var ready: CompletableDeferred<Boolean>? = null
    private var connectAddress: String? = null
    private var connectAttempts = 0
    private var discoveryStarted = false
    private var rssiJob: Job? = null
    private val notifyQueue = ArrayDeque<BluetoothGattCharacteristic>()

    private val scanCallback = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            val name = result.scanRecord?.deviceName ?: result.device.name ?: "ScreenLog"
            val found = FoundDevice(result.device.address, name, result.rssi)
            devices.value = (devices.value.filter { it.address != found.address } + found)
                .sortedByDescending { it.rssi }
        }

        override fun onScanFailed(errorCode: Int) {
            message.value = "Scan failed ($errorCode)"
            link.value = LinkState.Failed
        }
    }

    @SuppressLint("MissingPermission")
    fun startScan() {
        val scanner = adapter?.bluetoothLeScanner ?: run {
            message.value = "Bluetooth is off"
            link.value = LinkState.Failed
            return
        }
        devices.value = emptyList()
        link.value = LinkState.Scanning
        message.value = "Scanning. Shake the logger. It is visible for about 30 seconds, or the whole time it is on USB."
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(SERVICE_UUID)).build()
        val settings = ScanSettings.Builder()
            .setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY)
            .build()
        scanner.startScan(listOf(filter), settings, scanCallback)
    }

    @SuppressLint("MissingPermission")
    fun stopScan() {
        adapter?.bluetoothLeScanner?.stopScan(scanCallback)
        if (link.value == LinkState.Scanning) link.value = LinkState.Idle
    }

    @SuppressLint("MissingPermission")
    suspend fun connect(address: String) {
        if (!connectGate.tryLock()) {
            message.value = "Already connecting"
            return
        }
        try {
            if (link.value == LinkState.Ready && gatt?.device?.address == address) {
                message.value = "Connected"
                return
            }
            stopScan()
            disconnect()
            link.value = LinkState.Connecting
            message.value = "Connecting"
            delay(400)
            val device = adapter?.getRemoteDevice(address) ?: return
            connectAddress = address
            connectAttempts = 0
            discoveryStarted = false
            ready = CompletableDeferred()
            gatt = device.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE)
            val ok = withTimeoutOrNull(25_000) { ready?.await() } == true
            if (ok) connectAddress = null
            link.value = if (ok) LinkState.Ready else LinkState.Failed
            if (!ok && message.value == "Connecting") message.value = "Connection did not finish"
        } finally {
            connectGate.unlock()
        }
    }

    @SuppressLint("MissingPermission")
    fun disconnect() {
        connectAddress = null
        gatt?.disconnect()
        gatt?.close()
        gatt = null
        statusRead?.let { if (!it.isCompleted) it.complete(false) }
        statusRead = null
        status.value = null
        rssi.value = null
        rssiJob?.cancel()
        rssiJob = null
        discoveryStarted = false
        if (link.value == LinkState.Ready || link.value == LinkState.Connecting || link.value == LinkState.Bonding) {
            link.value = LinkState.Idle
        }
        finishReady(false)
    }

    @SuppressLint("MissingPermission")
    suspend fun download(startSequence: Long, onEvent: suspend (StreamEvent) -> Unit) {
        val request = requestChar ?: run {
            progress.value = TransferProgress(message = "Not connected")
            return
        }
        while (streamPackets.tryReceive().getOrNull() != null) {
            // drop a notification left over from a previous attempt
        }
        progress.value = TransferProgress(message = "Requesting from sequence $startSequence", busy = true)
        if (!write(request, encodeRequest(OP_START, 0, startSequence))) {
            progress.value = TransferProgress(message = "Start write failed")
            return
        }
        var inserted = 0
        var duplicates = 0
        var gaps = 0
        while (true) {
            val packet = withTimeoutOrNull(8_000) { streamPackets.receive() }
            if (packet == null) {
                write(request, encodeRequest(OP_ABORT, 0, 0))
                progress.value = TransferProgress(
                    message = "Timed out. Stored rows stay; sync again to resume.",
                    inserted = inserted,
                    duplicates = duplicates,
                    gaps = gaps,
                )
                return
            }
            when (val event = parseStream(packet)) {
                is StreamEvent.Records -> {
                    if (event.rows.isEmpty()) continue
                    onEvent(event)
                    val counts = event.rows
                    inserted += counts.size
                    val last = event.rows.last().sequence
                    if (!write(request, encodeRequest(OP_ACK, 0, last))) {
                        progress.value = TransferProgress(message = "Ack failed", inserted = inserted, gaps = gaps)
                        return
                    }
                }
                is StreamEvent.Gap -> {
                    onEvent(event)
                    gaps += 1
                    if (!write(request, encodeRequest(OP_ACK, 0, event.last))) {
                        progress.value = TransferProgress(message = "Ack failed", inserted = inserted, gaps = gaps)
                        return
                    }
                }
                is StreamEvent.Done -> {
                    onEvent(event)
                    progress.value = TransferProgress(
                        message = "Sync finished. Device newest sequence ${event.newest}.",
                        inserted = inserted,
                        duplicates = duplicates,
                        gaps = gaps,
                    )
                    return
                }
                null -> Unit
            }
            progress.value = TransferProgress(
                message = "Receiving",
                inserted = inserted,
                duplicates = duplicates,
                gaps = gaps,
                busy = true,
            )
        }
    }

    fun noteDuplicates(count: Int) {
        progress.value = progress.value.copy(duplicates = progress.value.duplicates + count, inserted = (progress.value.inserted - count).coerceAtLeast(0))
    }

    @SuppressLint("MissingPermission")
    suspend fun writeConfig(cfg: LoggerConfig): Boolean {
        val chr = configChar ?: return false
        val ok = write(chr, encodeConfig(cfg))
        if (ok) {
            delay(200)
            gatt?.readCharacteristic(chr)
        }
        return ok
    }

    @SuppressLint("MissingPermission")
    suspend fun writeClock(unixUtc: Long): Boolean {
        val chr = clockChar ?: return false
        return write(chr, encodeClock(unixUtc))
    }

    @SuppressLint("MissingPermission")
    suspend fun startLive(): Boolean {
        val chr = requestChar ?: return false
        if (link.value != LinkState.Ready) return false
        return write(chr, encodeRequest(OP_LIVE, 0, 0))
    }

    @SuppressLint("MissingPermission")
    suspend fun stopLive(): Boolean {
        val chr = requestChar ?: return false
        if (link.value != LinkState.Ready) return false
        return write(chr, encodeRequest(OP_LIVE_STOP, 0, 0))
    }

    @SuppressLint("MissingPermission")
    suspend fun eraseLog(): String? {
        val request = requestChar ?: return "Connect to the logger first"
        if (link.value != LinkState.Ready) return "Connect to the logger first"
        if (!write(request, encodeRequest(OP_ERASE, 0, 0))) return "Erase request failed"
        val deadline = System.currentTimeMillis() + 15_000
        while (System.currentTimeMillis() < deadline) {
            // A notification of the 56-byte status is dropped while the link
            // only carries 20 bytes. A read returns the whole value.
            readStatus()
            when (status.value?.eraseState) {
                ERASE_DONE -> return null
                ERASE_FAILED -> return "The logger could not erase its flash"
            }
            delay(200)
        }
        return "The logger did not confirm the erase."
    }

    @SuppressLint("MissingPermission")
    private suspend fun readStatus(): Boolean = ops.withLock {
        val g = gatt ?: return@withLock false
        val chr = statusChar ?: return@withLock false
        val done = CompletableDeferred<Boolean>()
        statusRead = done
        val started = g.readCharacteristic(chr)
        if (!started) {
            statusRead = null
            return@withLock false
        }
        val ok = withTimeoutOrNull(4_000) { done.await() } == true
        if (statusRead === done) statusRead = null
        ok
    }

    @SuppressLint("MissingPermission")
    private suspend fun write(chr: BluetoothGattCharacteristic, value: ByteArray): Boolean = ops.withLock {
        val g = gatt ?: return false
        val done = CompletableDeferred<Boolean>()
        writeResult = done
        val started = if (Build.VERSION.SDK_INT >= 33) {
            g.writeCharacteristic(chr, value, BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT) ==
                android.bluetooth.BluetoothStatusCodes.SUCCESS
        } else {
            @Suppress("DEPRECATION")
            chr.value = value
            @Suppress("DEPRECATION")
            g.writeCharacteristic(chr)
        }
        if (!started) return false
        withTimeoutOrNull(4_000) { done.await() } == true
    }

    @SuppressLint("MissingPermission")
    private suspend fun ensureBond(device: BluetoothDevice) {
        if (device.bondState == BluetoothDevice.BOND_BONDED) return
        link.value = LinkState.Bonding
        message.value = "Pairing. Accept the dialog if Android shows one."
        val done = CompletableDeferred<Unit>()
        val receiver = object : BroadcastReceiver() {
            override fun onReceive(c: Context, intent: Intent) {
                val extra = deviceExtra(intent) ?: return
                if (extra.address != device.address) return
                val state = intent.getIntExtra(BluetoothDevice.EXTRA_BOND_STATE, BluetoothDevice.BOND_NONE)
                if (state != BluetoothDevice.BOND_BONDING) done.complete(Unit)
            }
        }
        context.registerReceiver(receiver, IntentFilter(BluetoothDevice.ACTION_BOND_STATE_CHANGED))
        try {
            if (device.bondState == BluetoothDevice.BOND_NONE) device.createBond()
            withTimeoutOrNull(30_000) { done.await() }
        } finally {
            runCatching { context.unregisterReceiver(receiver) }
        }
    }

    private fun deviceExtra(intent: Intent): BluetoothDevice? {
        return if (Build.VERSION.SDK_INT >= 33) {
            intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE, BluetoothDevice::class.java)
        } else {
            @Suppress("DEPRECATION")
            intent.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
        }
    }

    private val callback: BluetoothGattCallback = object : BluetoothGattCallback() {
        @SuppressLint("MissingPermission")
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, newState: Int) {
            if (newState == BluetoothProfile.STATE_CONNECTED && status == BluetoothGatt.GATT_SUCCESS) {
                if (g != gatt) return
                scope.launch {
                    val requested = g.requestMtu(247)
                    if (!requested) {
                        startDiscovery(g)
                        return@launch
                    }
                    delay(1_500)
                    startDiscovery(g)
                }
            } else if (newState == BluetoothProfile.STATE_DISCONNECTED) {
                if (g != gatt) return
                val address = connectAddress
                val waiting = ready?.isCompleted == false
                if (address != null && waiting && connectAttempts < 2) {
                    connectAttempts++
                    message.value = "Link dropped (status $status). Reconnecting."
                    scope.launch {
                        delay(800)
                        if (connectAddress != address || ready?.isCompleted != false) return@launch
                        g.close()
                        discoveryStarted = false
                        gatt = adapter?.getRemoteDevice(address)
                            ?.connectGatt(context, false, callback, BluetoothDevice.TRANSPORT_LE)
                    }
                } else {
                    link.value = LinkState.Idle
                    message.value = "Disconnected (status $status)"
                    finishReady(false)
                }
            }
        }

        @SuppressLint("MissingPermission")
        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            if (g != gatt) return
            startDiscovery(g)
        }

        @SuppressLint("MissingPermission")
        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            if (g != gatt) return
            val service = g.getService(SERVICE_UUID)
            if (service == null) {
                message.value = "Screen service not found"
                finishReady(false)
                return
            }
            statusChar = service.getCharacteristic(STATUS_UUID)
            requestChar = service.getCharacteristic(REQUEST_UUID)
            streamChar = service.getCharacteristic(STREAM_UUID)
            configChar = service.getCharacteristic(CONFIG_UUID)
            clockChar = service.getCharacteristic(CLOCK_UUID)
            notifyQueue.clear()
            statusChar?.let { notifyQueue.add(it) }
            streamChar?.let { notifyQueue.add(it) }
            enableNext(g)
        }

        override fun onDescriptorWrite(g: BluetoothGatt, descriptor: BluetoothGattDescriptor, status: Int) {
            enableNext(g)
        }

        override fun onCharacteristicRead(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
            status: Int,
        ) {
            takeRead(characteristic, value, status)
        }

        @Deprecated("Legacy callback used below API 33")
        override fun onCharacteristicRead(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int,
        ) {
            @Suppress("DEPRECATION")
            takeRead(characteristic, characteristic.value ?: ByteArray(0), status)
        }

        override fun onCharacteristicWrite(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            status: Int,
        ) {
            val pending = writeResult
            writeResult = null
            pending?.let { if (!it.isCompleted) it.complete(status == BluetoothGatt.GATT_SUCCESS) }
        }

        override fun onCharacteristicChanged(
            g: BluetoothGatt,
            characteristic: BluetoothGattCharacteristic,
            value: ByteArray,
        ) {
            takeNotify(characteristic, value)
        }

        @Deprecated("Legacy callback used below API 33")
        override fun onCharacteristicChanged(g: BluetoothGatt, characteristic: BluetoothGattCharacteristic) {
            @Suppress("DEPRECATION")
            takeNotify(characteristic, characteristic.value ?: return)
        }

        override fun onReadRemoteRssi(g: BluetoothGatt, rssi: Int, status: Int) {
            if (g != gatt || status != BluetoothGatt.GATT_SUCCESS) return
            this@ScreenBleClient.rssi.value = rssi
        }
    }

    @SuppressLint("MissingPermission")
    private fun startDiscovery(g: BluetoothGatt) {
        if (g != gatt || discoveryStarted) return
        discoveryStarted = true
        g.discoverServices()
    }

    @SuppressLint("MissingPermission")
    private fun enableNext(g: BluetoothGatt) {
        val chr = notifyQueue.removeFirstOrNull()
        if (chr == null) {
            val statusChr = statusChar
            if (statusChr == null) finishReady(false) else g.readCharacteristic(statusChr)
            return
        }
        g.setCharacteristicNotification(chr, true)
        val cccd = chr.getDescriptor(CCCD_UUID)
        if (cccd == null) {
            enableNext(g)
            return
        }
        if (Build.VERSION.SDK_INT >= 33) {
            g.writeDescriptor(cccd, BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE)
        } else {
            @Suppress("DEPRECATION")
            cccd.value = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
            @Suppress("DEPRECATION")
            g.writeDescriptor(cccd)
        }
    }

    @SuppressLint("MissingPermission")
    private fun takeRead(characteristic: BluetoothGattCharacteristic, value: ByteArray, status: Int) {
        if (status != BluetoothGatt.GATT_SUCCESS) {
            val pending = statusRead
            if (pending != null && characteristic.uuid == STATUS_UUID) {
                statusRead = null
                if (!pending.isCompleted) pending.complete(false)
                return
            }
            finishReady(false)
            return
        }
        when (characteristic.uuid) {
            STATUS_UUID -> {
                noteStatus(value)
                val pending = statusRead
                if (pending != null) {
                    statusRead = null
                    if (!pending.isCompleted) pending.complete(true)
                } else {
                    val cfg = configChar
                    if (cfg != null) gatt?.readCharacteristic(cfg) else finishReady(true)
                }
            }
            CONFIG_UUID -> {
                config.value = parseConfig(value)
                message.value = "Connected"
                finishReady(true)
            }
        }
    }

    private fun finishReady(ok: Boolean) {
        val pending = ready
        if (pending != null && !pending.isCompleted) pending.complete(ok)
        if (ok) watchRssi()
    }

    @SuppressLint("MissingPermission")
    private fun watchRssi() {
        rssiJob?.cancel()
        rssiJob = scope.launch {
            while (isActive && gatt != null) {
                gatt?.readRemoteRssi()
                delay(2_000)
            }
        }
    }

    private val statusSerial = java.util.concurrent.atomic.AtomicInteger(0)

    private fun noteStatus(value: ByteArray) {
        parseStatus(value)?.let {
            status.value = it
            statusSerial.incrementAndGet()
        }
    }

    private fun takeNotify(characteristic: BluetoothGattCharacteristic, value: ByteArray) {
        when (characteristic.uuid) {
            STATUS_UUID -> noteStatus(value)
            STREAM_UUID -> {
                val live = parseLive(value)
                if (live != null) liveReadings.tryEmit(live)
                else streamPackets.trySend(value.copyOf())
            }
        }
    }
}
