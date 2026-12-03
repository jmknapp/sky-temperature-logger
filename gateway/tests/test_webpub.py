import json
import tempfile
import unittest
from pathlib import Path

from skytemp.protocol import (
    FLAG_AMBIENT_INVALID,
    FLAG_CHARGING,
    FLAG_CLOCK_SYNC,
    FLAG_SKY_INVALID,
    FLAG_TIME_VALID,
    SkyRecord,
)
from skytemp.screen_protocol import (
    FLAG_CLOCK_SYNC as SCREEN_CLOCK_SYNC,
    FLAG_TEMP_INVALID,
    FLAG_TIME_VALID as SCREEN_TIME_VALID,
    ScreenRecord,
)
from skytemp.screen_store import Store as ScreenStore
from skytemp.store import Store
from skytemp.webpub import build, publish


class WebPublishTest(unittest.TestCase):
    def test_plots_skip_events_and_keep_a_valid_channel(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        sky = Store(root / "sky.db")
        screen = ScreenStore(root / "screen.db")
        sky.add_records(1, 2, [
            SkyRecord(1, 1_700_000_000, -2000, 100, 4100, FLAG_TIME_VALID),
            SkyRecord(2, 1_700_000_300, -1800, 200, 4090, FLAG_TIME_VALID | FLAG_SKY_INVALID),
            SkyRecord(3, 1_700_000_600, 0, 0, 0, FLAG_TIME_VALID | FLAG_CLOCK_SYNC | FLAG_SKY_INVALID | FLAG_AMBIENT_INVALID),
            SkyRecord(4, 1_700_000_900, -1500, 300, 4200, FLAG_TIME_VALID | FLAG_CHARGING),
        ])
        screen.add_records(3, 4, [
            ScreenRecord(1, 1_700_001_000, 2100, 4500, 101325, 4000, SCREEN_TIME_VALID),
            ScreenRecord(2, 1_700_001_060, 0, 0, 0, 0, SCREEN_TIME_VALID | SCREEN_CLOCK_SYNC | FLAG_TEMP_INVALID),
        ])
        sky.close()
        screen.close()

        payload = build(root / "sky.db", root / "screen.db")
        self.assertEqual(
            [
                [1_700_000_000, -2000, 100, 4100, 0],
                [1_700_000_300, None, 200, 4090, 0],
                [1_700_000_900, -1500, 300, 4200, 1],
            ],
            payload["mlx"],
        )
        self.assertEqual([[1_700_001_000, 2100, 4500, 101325, 4000, 0]], payload["bmp"])
        blank = {"firmware": None, "ble": None, "name": None, "part": None, "die": None, "synced": None}
        self.assertEqual(blank, payload["devices"]["mlx"])
        self.assertEqual(blank, payload["devices"]["bmp"])

        dest = root / "site"
        path = publish(root / "sky.db", root / "screen.db", dest)
        saved = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(payload["mlx"], saved["mlx"])
        self.assertEqual(payload["devices"], saved["devices"])
        self.assertTrue((dest / "index.html").is_file())
        self.assertTrue((dest / "system" / "index.html").is_file())
        self.assertTrue((dest / "docs" / "MLX90614.pdf").read_bytes().startswith(b"%PDF-"))
        self.assertTrue((dest / "docs" / "BME280.pdf").read_bytes().startswith(b"%PDF-"))
        self.assertTrue((dest / "docs" / "SeeedSense.pdf").read_bytes().startswith(b"%PDF-"))

    def test_publishes_firmware_and_ble_from_the_last_status(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        sky = Store(root / "sky.db")
        screen = ScreenStore(root / "screen.db")
        sky.note_device(1, 2, "c0:01:79:6b:53:40", 1, "SkyLogger")
        sky.note_device(1, 2, "c0:01:79:6b:53:40", 4, "", 0x52840, 2512)
        run = sky.begin_run("c0:01:79:6b:53:40")
        sky.finish_run(
            run,
            device_lo=1,
            device_hi=2,
            start_sequence=1,
            inserted=1,
            duplicates=0,
            gaps=0,
            newest=1,
            message="done",
        )
        screen.note_device(3, 4, "C0:01:72:63:53:41", 2, "ScreenLog", 0x52840, -75)
        sky.close()
        screen.close()

        payload = build(root / "sky.db", root / "screen.db")
        mlx = payload["devices"]["mlx"]
        self.assertGreater(mlx.pop("synced"), 1_700_000_000)
        self.assertEqual(
            {"firmware": 4, "ble": "C0:01:79:6B:53:40", "name": "SkyLogger", "part": 0x52840, "die": 2512},
            mlx,
        )
        self.assertEqual(
            {
                "firmware": 2,
                "ble": "C0:01:72:63:53:41",
                "name": "ScreenLog",
                "part": 0x52840,
                "die": -75,
                "synced": None,
            },
            payload["devices"]["bmp"],
        )

    def test_ble_address_survives_until_a_status_is_stored(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        root = Path(folder.name)
        sky = Store(root / "sky.db")
        screen = ScreenStore(root / "screen.db")
        sky.begin_run("c0:01:79:6b:53:40")
        screen.begin_run("c0:01:72:63:53:41")
        sky.close()
        screen.close()

        payload = build(root / "sky.db", root / "screen.db")
        self.assertEqual(
            {
                "firmware": None,
                "ble": "C0:01:79:6B:53:40",
                "name": None,
                "part": None,
                "die": None,
                "synced": None,
            },
            payload["devices"]["mlx"],
        )
        self.assertEqual(
            {
                "firmware": None,
                "ble": "C0:01:72:63:53:41",
                "name": None,
                "part": None,
                "die": None,
                "synced": None,
            },
            payload["devices"]["bmp"],
        )


if __name__ == "__main__":
    unittest.main()
