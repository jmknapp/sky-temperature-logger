import json
import tempfile
import unittest
from pathlib import Path

from skytemp.delete_req import apply_delete_request
from skytemp.protocol import SkyRecord
from skytemp.screen_protocol import ScreenRecord
from skytemp.screen_store import Store as ScreenStore
from skytemp.store import Store


class DeleteRequestTest(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        root = Path(self._dir.name)
        self.web = root / "site"
        self.web.mkdir()
        (self.web.parent / "index-holder").write_text("", encoding="utf-8")
        self.sky = Store(root / "sky.db")
        self.screen = ScreenStore(root / "screen.db")
        self.sky.add_records(1, 2, [SkyRecord(1, 300, -1800, 500, 3900, 0)])
        self.screen.add_records(3, 4, [ScreenRecord(1, 60, 2100, 4500, 101325, 4000, 0)])

    def tearDown(self):
        self.sky.close()
        self.screen.close()
        self._dir.cleanup()

    def _request(self, payload: dict) -> None:
        path = self.web.parent / ".skytemp-delete.json"
        path.write_text(json.dumps(payload), encoding="utf-8")

    def test_yes_removes_the_named_logger_only(self):
        self._request({"id": "a", "which": "mlx", "confirm": "yes"})
        self.assertTrue(apply_delete_request(self.sky, self.screen, self.web))
        self.assertEqual(0, self.sky.count())
        self.assertEqual(1, self.screen.count())
        self.assertEqual(2, self.sky.next_sequence(1, 2))
        status = json.loads((self.web / "delete-status.json").read_text(encoding="utf-8"))
        self.assertTrue(status["ok"])
        self.assertEqual({"mlx": 1}, status["removed"])
        self.assertFalse((self.web.parent / ".skytemp-delete.json").exists())

    def test_missing_yes_does_not_delete(self):
        self._request({"id": "b", "which": "both", "confirm": "no"})
        apply_delete_request(self.sky, self.screen, self.web)
        self.assertEqual(1, self.sky.count())
        self.assertEqual(1, self.screen.count())
        status = json.loads((self.web / "delete-status.json").read_text(encoding="utf-8"))
        self.assertFalse(status["ok"])


if __name__ == "__main__":
    unittest.main()
