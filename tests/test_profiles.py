import pathlib
import sys
import unittest

REPO = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "evoker" / "tools"))

import profiles  # noqa: E402


class ProfileTests(unittest.TestCase):
    def test_signatures_are_unique(self):
        signatures = [
            (p["os_sig0"], p["os_sig1"], p["os_id_word"])
            for p in profiles.ordered_profiles()
        ]
        self.assertEqual(len(signatures), len(set(signatures)))

    def test_profile_blob_fits_resident_gap(self):
        # Profiles start at 0x7020 and must end before APPS_START (0x7280).
        self.assertLessEqual(0x7020 + len(profiles.profile_bytes()), 0x7280)

    def test_module_types_per_os(self):
        self.assertEqual(profiles.module_type_for_os("7.0.0.3996"), 15)
        self.assertEqual(profiles.module_type_for_os("7.1.0.4421"), 18)
        self.assertEqual(profiles.module_type_for_os("7.1.0.4404"), 18)
        with self.assertRaises(ValueError):
            profiles.module_type_for_os("7.2.0.1")


if __name__ == "__main__":
    unittest.main()
