package com.skytemp.screen

import androidx.room.InvalidationTracker
import androidx.room.RoomOpenDelegate
import androidx.room.migration.AutoMigrationSpec
import androidx.room.migration.Migration
import androidx.room.util.TableInfo
import androidx.room.util.TableInfo.Companion.read
import androidx.room.util.dropFtsSyncTriggers
import androidx.sqlite.SQLiteConnection
import androidx.sqlite.execSQL
import javax.`annotation`.processing.Generated
import kotlin.Lazy
import kotlin.String
import kotlin.Suppress
import kotlin.collections.List
import kotlin.collections.Map
import kotlin.collections.MutableList
import kotlin.collections.MutableMap
import kotlin.collections.MutableSet
import kotlin.collections.Set
import kotlin.collections.mutableListOf
import kotlin.collections.mutableMapOf
import kotlin.collections.mutableSetOf
import kotlin.reflect.KClass

@Generated(value = ["androidx.room.RoomProcessor"])
@Suppress(names = ["UNCHECKED_CAST", "DEPRECATION", "REDUNDANT_PROJECTION", "REMOVAL"])
public class ScreenDatabase_Impl : ScreenDatabase() {
  private val _screenDao: Lazy<ScreenDao> = lazy {
    ScreenDao_Impl(this)
  }

  protected override fun createOpenDelegate(): RoomOpenDelegate {
    val _openDelegate: RoomOpenDelegate = object : RoomOpenDelegate(1, "22f9714a95626561214712dac3a2a73a", "d6997b4772d8e9a54581aa7e26230235") {
      public override fun createAllTables(connection: SQLiteConnection) {
        connection.execSQL("CREATE TABLE IF NOT EXISTS `observations` (`id` INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, `deviceLo` INTEGER NOT NULL, `deviceHi` INTEGER NOT NULL, `sequence` INTEGER NOT NULL, `rawTimestamp` INTEGER NOT NULL, `timestampUtc` INTEGER NOT NULL, `tempCenti` INTEGER NOT NULL, `humidityCenti` INTEGER NOT NULL, `pressurePa` INTEGER NOT NULL, `batteryMv` INTEGER NOT NULL, `flags` INTEGER NOT NULL, `receivedAt` INTEGER NOT NULL)")
        connection.execSQL("CREATE UNIQUE INDEX IF NOT EXISTS `index_observations_deviceLo_deviceHi_sequence` ON `observations` (`deviceLo`, `deviceHi`, `sequence`)")
        connection.execSQL("CREATE TABLE IF NOT EXISTS `gaps` (`id` INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, `deviceLo` INTEGER NOT NULL, `deviceHi` INTEGER NOT NULL, `firstSequence` INTEGER NOT NULL, `lastSequence` INTEGER NOT NULL, `detectedAt` INTEGER NOT NULL)")
        connection.execSQL("CREATE TABLE IF NOT EXISTS room_master_table (id INTEGER PRIMARY KEY,identity_hash TEXT)")
        connection.execSQL("INSERT OR REPLACE INTO room_master_table (id,identity_hash) VALUES(42, '22f9714a95626561214712dac3a2a73a')")
      }

      public override fun dropAllTables(connection: SQLiteConnection) {
        connection.execSQL("DROP TABLE IF EXISTS `observations`")
        connection.execSQL("DROP TABLE IF EXISTS `gaps`")
      }

      public override fun onCreate(connection: SQLiteConnection) {
      }

      public override fun onOpen(connection: SQLiteConnection) {
        internalInitInvalidationTracker(connection)
      }

      public override fun onPreMigrate(connection: SQLiteConnection) {
        dropFtsSyncTriggers(connection)
      }

      public override fun onPostMigrate(connection: SQLiteConnection) {
      }

      public override fun onValidateSchema(connection: SQLiteConnection): RoomOpenDelegate.ValidationResult {
        val _columnsObservations: MutableMap<String, TableInfo.Column> = mutableMapOf()
        _columnsObservations.put("id", TableInfo.Column("id", "INTEGER", true, 1, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("deviceLo", TableInfo.Column("deviceLo", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("deviceHi", TableInfo.Column("deviceHi", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("sequence", TableInfo.Column("sequence", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("rawTimestamp", TableInfo.Column("rawTimestamp", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("timestampUtc", TableInfo.Column("timestampUtc", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("tempCenti", TableInfo.Column("tempCenti", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("humidityCenti", TableInfo.Column("humidityCenti", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("pressurePa", TableInfo.Column("pressurePa", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("batteryMv", TableInfo.Column("batteryMv", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("flags", TableInfo.Column("flags", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsObservations.put("receivedAt", TableInfo.Column("receivedAt", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        val _foreignKeysObservations: MutableSet<TableInfo.ForeignKey> = mutableSetOf()
        val _indicesObservations: MutableSet<TableInfo.Index> = mutableSetOf()
        _indicesObservations.add(TableInfo.Index("index_observations_deviceLo_deviceHi_sequence", true, listOf("deviceLo", "deviceHi", "sequence"), listOf("ASC", "ASC", "ASC")))
        val _infoObservations: TableInfo = TableInfo("observations", _columnsObservations, _foreignKeysObservations, _indicesObservations)
        val _existingObservations: TableInfo = read(connection, "observations")
        if (!_infoObservations.equals(_existingObservations)) {
          return RoomOpenDelegate.ValidationResult(false, """
              |observations(com.skytemp.screen.Observation).
              | Expected:
              |""".trimMargin() + _infoObservations + """
              |
              | Found:
              |""".trimMargin() + _existingObservations)
        }
        val _columnsGaps: MutableMap<String, TableInfo.Column> = mutableMapOf()
        _columnsGaps.put("id", TableInfo.Column("id", "INTEGER", true, 1, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsGaps.put("deviceLo", TableInfo.Column("deviceLo", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsGaps.put("deviceHi", TableInfo.Column("deviceHi", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsGaps.put("firstSequence", TableInfo.Column("firstSequence", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsGaps.put("lastSequence", TableInfo.Column("lastSequence", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        _columnsGaps.put("detectedAt", TableInfo.Column("detectedAt", "INTEGER", true, 0, null, TableInfo.CREATED_FROM_ENTITY))
        val _foreignKeysGaps: MutableSet<TableInfo.ForeignKey> = mutableSetOf()
        val _indicesGaps: MutableSet<TableInfo.Index> = mutableSetOf()
        val _infoGaps: TableInfo = TableInfo("gaps", _columnsGaps, _foreignKeysGaps, _indicesGaps)
        val _existingGaps: TableInfo = read(connection, "gaps")
        if (!_infoGaps.equals(_existingGaps)) {
          return RoomOpenDelegate.ValidationResult(false, """
              |gaps(com.skytemp.screen.GapRow).
              | Expected:
              |""".trimMargin() + _infoGaps + """
              |
              | Found:
              |""".trimMargin() + _existingGaps)
        }
        return RoomOpenDelegate.ValidationResult(true, null)
      }
    }
    return _openDelegate
  }

  protected override fun createInvalidationTracker(): InvalidationTracker {
    val _shadowTablesMap: MutableMap<String, String> = mutableMapOf()
    val _viewTables: MutableMap<String, Set<String>> = mutableMapOf()
    return InvalidationTracker(this, _shadowTablesMap, _viewTables, "observations", "gaps")
  }

  public override fun clearAllTables() {
    super.performClear(false, "observations", "gaps")
  }

  protected override fun getRequiredTypeConverterClasses(): Map<KClass<*>, List<KClass<*>>> {
    val _typeConvertersMap: MutableMap<KClass<*>, List<KClass<*>>> = mutableMapOf()
    _typeConvertersMap.put(ScreenDao::class, ScreenDao_Impl.getRequiredConverters())
    return _typeConvertersMap
  }

  public override fun getRequiredAutoMigrationSpecClasses(): Set<KClass<out AutoMigrationSpec>> {
    val _autoMigrationSpecsSet: MutableSet<KClass<out AutoMigrationSpec>> = mutableSetOf()
    return _autoMigrationSpecsSet
  }

  public override fun createAutoMigrations(autoMigrationSpecs: Map<KClass<out AutoMigrationSpec>, AutoMigrationSpec>): List<Migration> {
    val _autoMigrations: MutableList<Migration> = mutableListOf()
    return _autoMigrations
  }

  public override fun dao(): ScreenDao = _screenDao.value
}
