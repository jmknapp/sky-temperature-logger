package com.skytemp.monitor

import android.content.Context
import androidx.room.Dao
import androidx.room.Database
import androidx.room.Entity
import androidx.room.Index
import androidx.room.Insert
import androidx.room.OnConflictStrategy
import androidx.room.PrimaryKey
import androidx.room.Query
import androidx.room.Room
import androidx.room.RoomDatabase
import androidx.room.migration.Migration
import androidx.sqlite.db.SupportSQLiteDatabase
import kotlinx.coroutines.flow.Flow

@Entity(
    tableName = "observations",
    indices = [Index(value = ["deviceLo", "deviceHi", "sequence"], unique = true)],
)
data class Observation(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val deviceLo: Long,
    val deviceHi: Long,
    val sequence: Long,
    val rawTimestamp: Long,
    val timestampUtc: Long,
    val skyCenti: Int,
    val ambientCenti: Int,
    val batteryMv: Int,
    val flags: Int,
    val receivedAt: Long,
)

@Entity(tableName = "gaps")
data class GapRow(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val deviceLo: Long,
    val deviceHi: Long,
    val firstSequence: Long,
    val lastSequence: Long,
    val detectedAt: Long,
)

@Dao
interface SkyDao {
    @Insert(onConflict = OnConflictStrategy.IGNORE)
    suspend fun insertObservations(rows: List<Observation>): List<Long>

    @Insert
    suspend fun insertGap(row: GapRow)

    @Query("SELECT IFNULL(MAX(sequence), 0) + 1 FROM observations WHERE deviceLo = :lo AND deviceHi = :hi")
    suspend fun nextSequence(lo: Long, hi: Long): Long

    @Query("SELECT * FROM observations WHERE (flags & 384) = 0 ORDER BY sequence DESC LIMIT 1")
    fun observeLatest(): Flow<Observation?>

    @Query(
        """
        SELECT * FROM observations
        WHERE (flags & 384) = 0
          AND timestampUtc >= CASE WHEN :live != 0
                THEN CAST(strftime('%s','now') AS INTEGER) - :spanSeconds
                ELSE :start END
          AND timestampUtc <= CASE WHEN :live != 0
                THEN CAST(strftime('%s','now') AS INTEGER) + 7200
                ELSE :end END
        ORDER BY timestampUtc
        """,
    )
    fun observeWindow(live: Int, spanSeconds: Long, start: Long, end: Long): Flow<List<Observation>>

    @Query("SELECT COUNT(*) FROM observations")
    fun observeCount(): Flow<Int>

    @Query("SELECT * FROM gaps ORDER BY detectedAt DESC LIMIT 20")
    fun observeGaps(): Flow<List<GapRow>>

    @Query("SELECT * FROM observations ORDER BY sequence")
    suspend fun all(): List<Observation>

    @Query("SELECT DISTINCT deviceLo, deviceHi FROM observations")
    suspend fun devices(): List<DeviceKey>

    @Query("SELECT * FROM observations WHERE deviceLo = :lo AND deviceHi = :hi ORDER BY sequence")
    suspend fun forDevice(lo: Long, hi: Long): List<Observation>

    @Query("UPDATE observations SET timestampUtc = :utc WHERE id = :id")
    suspend fun setTimestamp(id: Long, utc: Long)

    @Query("DELETE FROM observations")
    suspend fun deleteAllObservations()

    @Query("DELETE FROM gaps")
    suspend fun deleteAllGaps()
}

data class DeviceKey(val deviceLo: Long, val deviceHi: Long)

@Database(entities = [Observation::class, GapRow::class], version = 2, exportSchema = false)
abstract class SkyDatabase : RoomDatabase() {
    abstract fun dao(): SkyDao

    companion object {
        private val migration1to2 = object : Migration(1, 2) {
            override fun migrate(db: SupportSQLiteDatabase) {
                db.execSQL("ALTER TABLE observations ADD COLUMN rawTimestamp INTEGER NOT NULL DEFAULT 0")
                db.execSQL("UPDATE observations SET rawTimestamp = timestampUtc")
            }
        }

        fun open(context: Context): SkyDatabase =
            Room.databaseBuilder(context, SkyDatabase::class.java, "sky.db")
                .addMigrations(migration1to2)
                .build()
    }
}
