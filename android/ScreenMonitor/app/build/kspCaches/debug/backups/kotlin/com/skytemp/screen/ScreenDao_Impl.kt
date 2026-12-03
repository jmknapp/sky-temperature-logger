package com.skytemp.screen

import androidx.room.EntityInsertAdapter
import androidx.room.RoomDatabase
import androidx.room.coroutines.createFlow
import androidx.room.util.getColumnIndexOrThrow
import androidx.room.util.performSuspending
import androidx.sqlite.SQLiteStatement
import javax.`annotation`.processing.Generated
import kotlin.Int
import kotlin.Long
import kotlin.String
import kotlin.Suppress
import kotlin.Unit
import kotlin.collections.List
import kotlin.collections.MutableList
import kotlin.collections.mutableListOf
import kotlin.reflect.KClass
import kotlinx.coroutines.flow.Flow

@Generated(value = ["androidx.room.RoomProcessor"])
@Suppress(names = ["UNCHECKED_CAST", "DEPRECATION", "REDUNDANT_PROJECTION", "REMOVAL"])
public class ScreenDao_Impl(
  __db: RoomDatabase,
) : ScreenDao {
  private val __db: RoomDatabase

  private val __insertAdapterOfObservation: EntityInsertAdapter<Observation>

  private val __insertAdapterOfGapRow: EntityInsertAdapter<GapRow>
  init {
    this.__db = __db
    this.__insertAdapterOfObservation = object : EntityInsertAdapter<Observation>() {
      protected override fun createQuery(): String = "INSERT OR IGNORE INTO `observations` (`id`,`deviceLo`,`deviceHi`,`sequence`,`rawTimestamp`,`timestampUtc`,`tempCenti`,`humidityCenti`,`pressurePa`,`batteryMv`,`flags`,`receivedAt`) VALUES (nullif(?, 0),?,?,?,?,?,?,?,?,?,?,?)"

      protected override fun bind(statement: SQLiteStatement, entity: Observation) {
        statement.bindLong(1, entity.id)
        statement.bindLong(2, entity.deviceLo)
        statement.bindLong(3, entity.deviceHi)
        statement.bindLong(4, entity.sequence)
        statement.bindLong(5, entity.rawTimestamp)
        statement.bindLong(6, entity.timestampUtc)
        statement.bindLong(7, entity.tempCenti.toLong())
        statement.bindLong(8, entity.humidityCenti.toLong())
        statement.bindLong(9, entity.pressurePa)
        statement.bindLong(10, entity.batteryMv.toLong())
        statement.bindLong(11, entity.flags.toLong())
        statement.bindLong(12, entity.receivedAt)
      }
    }
    this.__insertAdapterOfGapRow = object : EntityInsertAdapter<GapRow>() {
      protected override fun createQuery(): String = "INSERT OR ABORT INTO `gaps` (`id`,`deviceLo`,`deviceHi`,`firstSequence`,`lastSequence`,`detectedAt`) VALUES (nullif(?, 0),?,?,?,?,?)"

      protected override fun bind(statement: SQLiteStatement, entity: GapRow) {
        statement.bindLong(1, entity.id)
        statement.bindLong(2, entity.deviceLo)
        statement.bindLong(3, entity.deviceHi)
        statement.bindLong(4, entity.firstSequence)
        statement.bindLong(5, entity.lastSequence)
        statement.bindLong(6, entity.detectedAt)
      }
    }
  }

  public override suspend fun insertObservations(rows: List<Observation>): List<Long> = performSuspending(__db, false, true) { _connection ->
    val _result: List<Long> = __insertAdapterOfObservation.insertAndReturnIdsList(_connection, rows)
    _result
  }

  public override suspend fun insertGap(row: GapRow): Unit = performSuspending(__db, false, true) { _connection ->
    __insertAdapterOfGapRow.insert(_connection, row)
  }

  public override suspend fun nextSequence(lo: Long, hi: Long): Long {
    val _sql: String = "SELECT IFNULL(MAX(sequence), 0) + 1 FROM observations WHERE deviceLo = ? AND deviceHi = ?"
    return performSuspending(__db, true, false) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        var _argIndex: Int = 1
        _stmt.bindLong(_argIndex, lo)
        _argIndex = 2
        _stmt.bindLong(_argIndex, hi)
        val _result: Long
        if (_stmt.step()) {
          val _tmp: Long
          _tmp = _stmt.getLong(0)
          _result = _tmp
        } else {
          _result = 0L
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override fun observeLatest(): Flow<Observation?> {
    val _sql: String = "SELECT * FROM observations WHERE (flags & 384) = 0 ORDER BY sequence DESC LIMIT 1"
    return createFlow(__db, false, arrayOf("observations")) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        val _columnIndexOfId: Int = getColumnIndexOrThrow(_stmt, "id")
        val _columnIndexOfDeviceLo: Int = getColumnIndexOrThrow(_stmt, "deviceLo")
        val _columnIndexOfDeviceHi: Int = getColumnIndexOrThrow(_stmt, "deviceHi")
        val _columnIndexOfSequence: Int = getColumnIndexOrThrow(_stmt, "sequence")
        val _columnIndexOfRawTimestamp: Int = getColumnIndexOrThrow(_stmt, "rawTimestamp")
        val _columnIndexOfTimestampUtc: Int = getColumnIndexOrThrow(_stmt, "timestampUtc")
        val _columnIndexOfTempCenti: Int = getColumnIndexOrThrow(_stmt, "tempCenti")
        val _columnIndexOfHumidityCenti: Int = getColumnIndexOrThrow(_stmt, "humidityCenti")
        val _columnIndexOfPressurePa: Int = getColumnIndexOrThrow(_stmt, "pressurePa")
        val _columnIndexOfBatteryMv: Int = getColumnIndexOrThrow(_stmt, "batteryMv")
        val _columnIndexOfFlags: Int = getColumnIndexOrThrow(_stmt, "flags")
        val _columnIndexOfReceivedAt: Int = getColumnIndexOrThrow(_stmt, "receivedAt")
        val _result: Observation?
        if (_stmt.step()) {
          val _tmpId: Long
          _tmpId = _stmt.getLong(_columnIndexOfId)
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          val _tmpSequence: Long
          _tmpSequence = _stmt.getLong(_columnIndexOfSequence)
          val _tmpRawTimestamp: Long
          _tmpRawTimestamp = _stmt.getLong(_columnIndexOfRawTimestamp)
          val _tmpTimestampUtc: Long
          _tmpTimestampUtc = _stmt.getLong(_columnIndexOfTimestampUtc)
          val _tmpTempCenti: Int
          _tmpTempCenti = _stmt.getLong(_columnIndexOfTempCenti).toInt()
          val _tmpHumidityCenti: Int
          _tmpHumidityCenti = _stmt.getLong(_columnIndexOfHumidityCenti).toInt()
          val _tmpPressurePa: Long
          _tmpPressurePa = _stmt.getLong(_columnIndexOfPressurePa)
          val _tmpBatteryMv: Int
          _tmpBatteryMv = _stmt.getLong(_columnIndexOfBatteryMv).toInt()
          val _tmpFlags: Int
          _tmpFlags = _stmt.getLong(_columnIndexOfFlags).toInt()
          val _tmpReceivedAt: Long
          _tmpReceivedAt = _stmt.getLong(_columnIndexOfReceivedAt)
          _result = Observation(_tmpId,_tmpDeviceLo,_tmpDeviceHi,_tmpSequence,_tmpRawTimestamp,_tmpTimestampUtc,_tmpTempCenti,_tmpHumidityCenti,_tmpPressurePa,_tmpBatteryMv,_tmpFlags,_tmpReceivedAt)
        } else {
          _result = null
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override fun observeWindow(
    live: Int,
    spanSeconds: Long,
    start: Long,
    end: Long,
  ): Flow<List<Observation>> {
    val _sql: String = """
        |
        |        SELECT * FROM observations
        |        WHERE (flags & 384) = 0
        |          AND timestampUtc >= CASE WHEN ? != 0
        |                THEN CAST(strftime('%s','now') AS INTEGER) - ?
        |                ELSE ? END
        |          AND timestampUtc <= CASE WHEN ? != 0
        |                THEN CAST(strftime('%s','now') AS INTEGER) + 7200
        |                ELSE ? END
        |        ORDER BY timestampUtc
        |        
        """.trimMargin()
    return createFlow(__db, false, arrayOf("observations")) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        var _argIndex: Int = 1
        _stmt.bindLong(_argIndex, live.toLong())
        _argIndex = 2
        _stmt.bindLong(_argIndex, spanSeconds)
        _argIndex = 3
        _stmt.bindLong(_argIndex, start)
        _argIndex = 4
        _stmt.bindLong(_argIndex, live.toLong())
        _argIndex = 5
        _stmt.bindLong(_argIndex, end)
        val _columnIndexOfId: Int = getColumnIndexOrThrow(_stmt, "id")
        val _columnIndexOfDeviceLo: Int = getColumnIndexOrThrow(_stmt, "deviceLo")
        val _columnIndexOfDeviceHi: Int = getColumnIndexOrThrow(_stmt, "deviceHi")
        val _columnIndexOfSequence: Int = getColumnIndexOrThrow(_stmt, "sequence")
        val _columnIndexOfRawTimestamp: Int = getColumnIndexOrThrow(_stmt, "rawTimestamp")
        val _columnIndexOfTimestampUtc: Int = getColumnIndexOrThrow(_stmt, "timestampUtc")
        val _columnIndexOfTempCenti: Int = getColumnIndexOrThrow(_stmt, "tempCenti")
        val _columnIndexOfHumidityCenti: Int = getColumnIndexOrThrow(_stmt, "humidityCenti")
        val _columnIndexOfPressurePa: Int = getColumnIndexOrThrow(_stmt, "pressurePa")
        val _columnIndexOfBatteryMv: Int = getColumnIndexOrThrow(_stmt, "batteryMv")
        val _columnIndexOfFlags: Int = getColumnIndexOrThrow(_stmt, "flags")
        val _columnIndexOfReceivedAt: Int = getColumnIndexOrThrow(_stmt, "receivedAt")
        val _result: MutableList<Observation> = mutableListOf()
        while (_stmt.step()) {
          val _item: Observation
          val _tmpId: Long
          _tmpId = _stmt.getLong(_columnIndexOfId)
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          val _tmpSequence: Long
          _tmpSequence = _stmt.getLong(_columnIndexOfSequence)
          val _tmpRawTimestamp: Long
          _tmpRawTimestamp = _stmt.getLong(_columnIndexOfRawTimestamp)
          val _tmpTimestampUtc: Long
          _tmpTimestampUtc = _stmt.getLong(_columnIndexOfTimestampUtc)
          val _tmpTempCenti: Int
          _tmpTempCenti = _stmt.getLong(_columnIndexOfTempCenti).toInt()
          val _tmpHumidityCenti: Int
          _tmpHumidityCenti = _stmt.getLong(_columnIndexOfHumidityCenti).toInt()
          val _tmpPressurePa: Long
          _tmpPressurePa = _stmt.getLong(_columnIndexOfPressurePa)
          val _tmpBatteryMv: Int
          _tmpBatteryMv = _stmt.getLong(_columnIndexOfBatteryMv).toInt()
          val _tmpFlags: Int
          _tmpFlags = _stmt.getLong(_columnIndexOfFlags).toInt()
          val _tmpReceivedAt: Long
          _tmpReceivedAt = _stmt.getLong(_columnIndexOfReceivedAt)
          _item = Observation(_tmpId,_tmpDeviceLo,_tmpDeviceHi,_tmpSequence,_tmpRawTimestamp,_tmpTimestampUtc,_tmpTempCenti,_tmpHumidityCenti,_tmpPressurePa,_tmpBatteryMv,_tmpFlags,_tmpReceivedAt)
          _result.add(_item)
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override fun observeCount(): Flow<Int> {
    val _sql: String = "SELECT COUNT(*) FROM observations"
    return createFlow(__db, false, arrayOf("observations")) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        val _result: Int
        if (_stmt.step()) {
          val _tmp: Int
          _tmp = _stmt.getLong(0).toInt()
          _result = _tmp
        } else {
          _result = 0
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override fun observeGaps(): Flow<List<GapRow>> {
    val _sql: String = "SELECT * FROM gaps ORDER BY detectedAt DESC LIMIT 20"
    return createFlow(__db, false, arrayOf("gaps")) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        val _columnIndexOfId: Int = getColumnIndexOrThrow(_stmt, "id")
        val _columnIndexOfDeviceLo: Int = getColumnIndexOrThrow(_stmt, "deviceLo")
        val _columnIndexOfDeviceHi: Int = getColumnIndexOrThrow(_stmt, "deviceHi")
        val _columnIndexOfFirstSequence: Int = getColumnIndexOrThrow(_stmt, "firstSequence")
        val _columnIndexOfLastSequence: Int = getColumnIndexOrThrow(_stmt, "lastSequence")
        val _columnIndexOfDetectedAt: Int = getColumnIndexOrThrow(_stmt, "detectedAt")
        val _result: MutableList<GapRow> = mutableListOf()
        while (_stmt.step()) {
          val _item: GapRow
          val _tmpId: Long
          _tmpId = _stmt.getLong(_columnIndexOfId)
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          val _tmpFirstSequence: Long
          _tmpFirstSequence = _stmt.getLong(_columnIndexOfFirstSequence)
          val _tmpLastSequence: Long
          _tmpLastSequence = _stmt.getLong(_columnIndexOfLastSequence)
          val _tmpDetectedAt: Long
          _tmpDetectedAt = _stmt.getLong(_columnIndexOfDetectedAt)
          _item = GapRow(_tmpId,_tmpDeviceLo,_tmpDeviceHi,_tmpFirstSequence,_tmpLastSequence,_tmpDetectedAt)
          _result.add(_item)
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun all(): List<Observation> {
    val _sql: String = "SELECT * FROM observations ORDER BY sequence"
    return performSuspending(__db, true, false) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        val _columnIndexOfId: Int = getColumnIndexOrThrow(_stmt, "id")
        val _columnIndexOfDeviceLo: Int = getColumnIndexOrThrow(_stmt, "deviceLo")
        val _columnIndexOfDeviceHi: Int = getColumnIndexOrThrow(_stmt, "deviceHi")
        val _columnIndexOfSequence: Int = getColumnIndexOrThrow(_stmt, "sequence")
        val _columnIndexOfRawTimestamp: Int = getColumnIndexOrThrow(_stmt, "rawTimestamp")
        val _columnIndexOfTimestampUtc: Int = getColumnIndexOrThrow(_stmt, "timestampUtc")
        val _columnIndexOfTempCenti: Int = getColumnIndexOrThrow(_stmt, "tempCenti")
        val _columnIndexOfHumidityCenti: Int = getColumnIndexOrThrow(_stmt, "humidityCenti")
        val _columnIndexOfPressurePa: Int = getColumnIndexOrThrow(_stmt, "pressurePa")
        val _columnIndexOfBatteryMv: Int = getColumnIndexOrThrow(_stmt, "batteryMv")
        val _columnIndexOfFlags: Int = getColumnIndexOrThrow(_stmt, "flags")
        val _columnIndexOfReceivedAt: Int = getColumnIndexOrThrow(_stmt, "receivedAt")
        val _result: MutableList<Observation> = mutableListOf()
        while (_stmt.step()) {
          val _item: Observation
          val _tmpId: Long
          _tmpId = _stmt.getLong(_columnIndexOfId)
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          val _tmpSequence: Long
          _tmpSequence = _stmt.getLong(_columnIndexOfSequence)
          val _tmpRawTimestamp: Long
          _tmpRawTimestamp = _stmt.getLong(_columnIndexOfRawTimestamp)
          val _tmpTimestampUtc: Long
          _tmpTimestampUtc = _stmt.getLong(_columnIndexOfTimestampUtc)
          val _tmpTempCenti: Int
          _tmpTempCenti = _stmt.getLong(_columnIndexOfTempCenti).toInt()
          val _tmpHumidityCenti: Int
          _tmpHumidityCenti = _stmt.getLong(_columnIndexOfHumidityCenti).toInt()
          val _tmpPressurePa: Long
          _tmpPressurePa = _stmt.getLong(_columnIndexOfPressurePa)
          val _tmpBatteryMv: Int
          _tmpBatteryMv = _stmt.getLong(_columnIndexOfBatteryMv).toInt()
          val _tmpFlags: Int
          _tmpFlags = _stmt.getLong(_columnIndexOfFlags).toInt()
          val _tmpReceivedAt: Long
          _tmpReceivedAt = _stmt.getLong(_columnIndexOfReceivedAt)
          _item = Observation(_tmpId,_tmpDeviceLo,_tmpDeviceHi,_tmpSequence,_tmpRawTimestamp,_tmpTimestampUtc,_tmpTempCenti,_tmpHumidityCenti,_tmpPressurePa,_tmpBatteryMv,_tmpFlags,_tmpReceivedAt)
          _result.add(_item)
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun devices(): List<DeviceKey> {
    val _sql: String = "SELECT DISTINCT deviceLo, deviceHi FROM observations"
    return performSuspending(__db, true, false) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        val _columnIndexOfDeviceLo: Int = 0
        val _columnIndexOfDeviceHi: Int = 1
        val _result: MutableList<DeviceKey> = mutableListOf()
        while (_stmt.step()) {
          val _item: DeviceKey
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          _item = DeviceKey(_tmpDeviceLo,_tmpDeviceHi)
          _result.add(_item)
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun forDevice(lo: Long, hi: Long): List<Observation> {
    val _sql: String = "SELECT * FROM observations WHERE deviceLo = ? AND deviceHi = ? ORDER BY sequence"
    return performSuspending(__db, true, false) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        var _argIndex: Int = 1
        _stmt.bindLong(_argIndex, lo)
        _argIndex = 2
        _stmt.bindLong(_argIndex, hi)
        val _columnIndexOfId: Int = getColumnIndexOrThrow(_stmt, "id")
        val _columnIndexOfDeviceLo: Int = getColumnIndexOrThrow(_stmt, "deviceLo")
        val _columnIndexOfDeviceHi: Int = getColumnIndexOrThrow(_stmt, "deviceHi")
        val _columnIndexOfSequence: Int = getColumnIndexOrThrow(_stmt, "sequence")
        val _columnIndexOfRawTimestamp: Int = getColumnIndexOrThrow(_stmt, "rawTimestamp")
        val _columnIndexOfTimestampUtc: Int = getColumnIndexOrThrow(_stmt, "timestampUtc")
        val _columnIndexOfTempCenti: Int = getColumnIndexOrThrow(_stmt, "tempCenti")
        val _columnIndexOfHumidityCenti: Int = getColumnIndexOrThrow(_stmt, "humidityCenti")
        val _columnIndexOfPressurePa: Int = getColumnIndexOrThrow(_stmt, "pressurePa")
        val _columnIndexOfBatteryMv: Int = getColumnIndexOrThrow(_stmt, "batteryMv")
        val _columnIndexOfFlags: Int = getColumnIndexOrThrow(_stmt, "flags")
        val _columnIndexOfReceivedAt: Int = getColumnIndexOrThrow(_stmt, "receivedAt")
        val _result: MutableList<Observation> = mutableListOf()
        while (_stmt.step()) {
          val _item: Observation
          val _tmpId: Long
          _tmpId = _stmt.getLong(_columnIndexOfId)
          val _tmpDeviceLo: Long
          _tmpDeviceLo = _stmt.getLong(_columnIndexOfDeviceLo)
          val _tmpDeviceHi: Long
          _tmpDeviceHi = _stmt.getLong(_columnIndexOfDeviceHi)
          val _tmpSequence: Long
          _tmpSequence = _stmt.getLong(_columnIndexOfSequence)
          val _tmpRawTimestamp: Long
          _tmpRawTimestamp = _stmt.getLong(_columnIndexOfRawTimestamp)
          val _tmpTimestampUtc: Long
          _tmpTimestampUtc = _stmt.getLong(_columnIndexOfTimestampUtc)
          val _tmpTempCenti: Int
          _tmpTempCenti = _stmt.getLong(_columnIndexOfTempCenti).toInt()
          val _tmpHumidityCenti: Int
          _tmpHumidityCenti = _stmt.getLong(_columnIndexOfHumidityCenti).toInt()
          val _tmpPressurePa: Long
          _tmpPressurePa = _stmt.getLong(_columnIndexOfPressurePa)
          val _tmpBatteryMv: Int
          _tmpBatteryMv = _stmt.getLong(_columnIndexOfBatteryMv).toInt()
          val _tmpFlags: Int
          _tmpFlags = _stmt.getLong(_columnIndexOfFlags).toInt()
          val _tmpReceivedAt: Long
          _tmpReceivedAt = _stmt.getLong(_columnIndexOfReceivedAt)
          _item = Observation(_tmpId,_tmpDeviceLo,_tmpDeviceHi,_tmpSequence,_tmpRawTimestamp,_tmpTimestampUtc,_tmpTempCenti,_tmpHumidityCenti,_tmpPressurePa,_tmpBatteryMv,_tmpFlags,_tmpReceivedAt)
          _result.add(_item)
        }
        _result
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun setTimestamp(id: Long, utc: Long) {
    val _sql: String = "UPDATE observations SET timestampUtc = ? WHERE id = ?"
    return performSuspending(__db, false, true) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        var _argIndex: Int = 1
        _stmt.bindLong(_argIndex, utc)
        _argIndex = 2
        _stmt.bindLong(_argIndex, id)
        _stmt.step()
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun deleteAllObservations() {
    val _sql: String = "DELETE FROM observations"
    return performSuspending(__db, false, true) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        _stmt.step()
      } finally {
        _stmt.close()
      }
    }
  }

  public override suspend fun deleteAllGaps() {
    val _sql: String = "DELETE FROM gaps"
    return performSuspending(__db, false, true) { _connection ->
      val _stmt: SQLiteStatement = _connection.prepare(_sql)
      try {
        _stmt.step()
      } finally {
        _stmt.close()
      }
    }
  }

  public companion object {
    public fun getRequiredConverters(): List<KClass<*>> = emptyList()
  }
}
