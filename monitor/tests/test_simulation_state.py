import unittest

from monitor.simulation_state import SimulationState


class SimulationStateTests(unittest.TestCase):
    def test_decodes_complete_snapshot(self) -> None:
        snapshot = SimulationState.from_dict(
            {
                "status": "running",
                "elapsedSeconds": 4,
                "activeAtoms": 23,
                "availableEnergy": 812,
                "inhibitor": {
                    "enabled": True,
                    "blockPercent": 35,
                    "absorbPercent": 40,
                    "adjustments": 2,
                },
                "lastSecond": {
                    "activations": 10,
                    "fissions": 6,
                    "waste": 2,
                    "produced": 420,
                    "consumed": 200,
                    "absorbed": 80,
                },
                "totals": {
                    "atoms": 31,
                    "activations": 40,
                    "fissions": 22,
                    "waste": 8,
                    "produced": 1400,
                    "consumed": 800,
                    "absorbed": 210,
                    "blocked": 3,
                },
            }
        )

        self.assertTrue(snapshot.is_running)
        self.assertEqual(snapshot.active_atoms, 23)
        self.assertEqual(snapshot.inhibitor.absorb_percent, 40)
        self.assertEqual(snapshot.totals.fissions, 22)

    def test_rejects_boolean_where_integer_is_required(self) -> None:
        with self.assertRaisesRegex(ValueError, "activeAtoms"):
            SimulationState.from_dict({"activeAtoms": True})


if __name__ == "__main__":
    unittest.main()
