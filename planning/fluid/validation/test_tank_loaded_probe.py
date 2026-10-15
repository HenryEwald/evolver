"""Safety checks for receipt assessment, independent of expensive CLI runs."""
import importlib.util
import contextlib
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock

spec = importlib.util.spec_from_file_location("probe", Path(__file__).with_name("tank-loaded-probe.py"))
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class ProbeAuditTests(unittest.TestCase):
    def fixture(self, **changes):
        values = [0.5, 0.3, 10, 9.9, 0.5 * probe.TANK_VOLUME, 0, 0.2, 0.1, 0, -0.2, -0.1,
                  0, 0, 0, 600, 1, 100, 294, 196, 0, 0]
        for index, value in changes.items():
            values[int(index)] = value
        return "PT11_ROW," + ",".join(map(str, values)) + "\nPT11_TOPOLOGY,0.5,0.3,0\n"

    def assess(self, text):
        return probe.audit(text, [0.5], 0.3)

    def test_complete(self):
        self.assertTrue(self.assess(self.fixture())["diagnostic_bounds_pass"])

    def test_obstacle_crossing_overrides_energy_convergence(self):
        self.assertFalse(self.assess(self.fixture(**{"12": 3}))["diagnostic_bounds_pass"])

    def test_shallow_rim_depth_is_permitted_but_deep_is_not(self):
        self.assertTrue(self.assess(self.fixture(**{"13": 0.019}))["diagnostic_bounds_pass"])
        self.assertFalse(self.assess(self.fixture(**{"13": 0.021}))["diagnostic_bounds_pass"])
        self.assertFalse(self.assess(self.fixture(**{"13": -0.001}))["diagnostic_bounds_pass"])

    def test_claimed_residual_cannot_hide_wrong_physical_volume(self):
        self.assertFalse(self.assess(self.fixture(**{"4": 2.93, "20": 0}))["diagnostic_bounds_pass"])

    def test_area_iterations_and_identity_match_cpp_gate(self):
        for changes in ({"2": 0}, {"14": 0}, {"14": 6001}, {"0": 0.5 + 1e-13}):
            with self.subTest(changes=changes):
                self.assertFalse(self.assess(self.fixture(**changes))["diagnostic_bounds_pass"])

    def test_topology_order_matches_observation_order(self):
        second = self.fixture().replace("0.5,0.3", "0.8,0.3").splitlines()
        fields = second[0].split(",")
        fields[5] = str(0.2 * probe.TANK_VOLUME)
        second[0] = ",".join(fields)
        first = self.fixture().splitlines()
        ordered = "\n".join([first[0], second[0], first[1], second[1]])
        self.assertTrue(probe.audit(ordered, [0.5, 0.8], 0.3)["diagnostic_bounds_pass"])
        reversed_meshes = "\n".join([first[0], second[0], second[1], first[1]])
        self.assertFalse(probe.audit(reversed_meshes, [0.5, 0.8], 0.3)["diagnostic_bounds_pass"])

    def test_reject_invalid_rows(self):
        for index, value in (("15", 0), ("20", 1.1e-7), ("20", -1),
                             ("11", -1.1e-9), ("19", -1.1e-8), ("12", 0.5),
                             ("14", -1), ("3", float("nan")), ("4", 0), ("18", 40001)):
            with self.subTest(index=index, value=value):
                self.assertFalse(self.assess(self.fixture(**{index: value}))["diagnostic_bounds_pass"])

    def test_reject_incomplete_duplicate_and_malformed(self):
        for text in ("", self.fixture() * 2, self.fixture().replace("PT11_TOPOLOGY,", "noise,"),
                     self.fixture() + "PT11_ROW,1,2\n",
                     self.fixture().replace("0.5,0.3,0\n", "0.5,0.3,nan\n")):
            with self.subTest(text=text):
                self.assertFalse(self.assess(text)["diagnostic_bounds_pass"])

    def test_numbered_warning_and_error(self):
        self.assertFalse(self.assess(self.fixture() + "WARNING 1055: projection\n")["diagnostic_bounds_pass"])
        self.assertFalse(self.assess(self.fixture() + "ERROR 3234: aborted\n")["diagnostic_bounds_pass"])
        self.assertTrue(self.assess(self.fixture() + "WARNING 1792: projection\n")["diagnostic_bounds_pass"])

    def test_syntax_errors_and_diagnostic_case_match_cpp_gate(self):
        for diagnostic in ("syntax error", "Syntax error in input", "error 3234 aborted",
                           "error: aborted", "warning 1055 projection"):
            with self.subTest(diagnostic=diagnostic):
                self.assertFalse(self.assess(self.fixture() + diagnostic + "\n")["diagnostic_bounds_pass"])

    def test_echo_is_not_a_row(self):
        self.assertTrue(self.assess('printf "PT11_ROW,%.17g";\n' + self.fixture())["diagnostic_bounds_pass"])

    def test_malformed_marker_cannot_hide_beside_valid_rows(self):
        for marker in ("PT11_ROW", "PT11_ROW_bad,1,2", "PT11_ROW,%g",
                       "PT11_TOPOLOGY", "PT11_TOPOLOGY_bad,0.5,0.3,0",
                       "PT11_TOPOLOGY,%g,%g,%d"):
            with self.subTest(marker=marker):
                self.assertFalse(self.assess(self.fixture() + marker + "\n")["diagnostic_bounds_pass"])

    def test_cli_prompts_are_removed_without_matching_echoes(self):
        text = 'more> printf "PT11_ROW,%.17g";\nEnter command: Enter command: ' + self.fixture()
        self.assertTrue(self.assess(text)["diagnostic_bounds_pass"])


class CheckpointReceiptTests(unittest.TestCase):
    def run_probe(self, root, outcome):
        checkpoint = root / "start.dmp"
        commands = root / "input.cmd"
        final = root / "final.dmp"
        checkpoint.write_bytes(b"original checkpoint")
        commands.write_bytes(b"supplied commands\n")
        cli = root / "build-native/bin/evolver.exe"
        cli.parent.mkdir(parents=True)
        cli.write_bytes(b"test CLI identity")
        source = root / "planning/fluid/validation/tank-loaded-probe.py"
        source.parent.mkdir(parents=True)
        source.write_bytes(Path(probe.__file__).read_bytes())

        def execute(*args, **kwargs):
            kwargs["stdout"].write(ProbeAuditTests().fixture().encode())
            if outcome == "complete":
                final.write_bytes(b"new evolved checkpoint")
            elif outcome == "empty":
                final.touch()
            elif outcome in ("timeout", "partial-timeout"):
                if outcome == "partial-timeout":
                    final.write_bytes(b"partial diagnostic checkpoint")
                raise subprocess.TimeoutExpired("test CLI", 1)
            return subprocess.CompletedProcess([], 0)

        argv = ["probe", str(checkpoint), str(commands), str(root / "output"),
                "--fills", "0.5", "--final-checkpoint", str(final)]
        with mock.patch.object(probe, "__file__", str(source)), \
                mock.patch("sys.argv", argv), \
                mock.patch.object(probe.subprocess, "run", side_effect=execute) as run, \
                contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            if outcome == "existing":
                final.write_bytes(b"preserved checkpoint")
                with self.assertRaises(SystemExit):
                    probe.main()
                run.assert_not_called()
                self.assertEqual(final.read_bytes(), b"preserved checkpoint")
                self.assertFalse((root / "output").exists())
                return
            code = probe.main()
        receipt = json.loads((root / "output/receipt.json").read_text())
        self.assertFalse(receipt["pt2_acceptance"])
        self.assertEqual(checkpoint.read_bytes(), b"original checkpoint")
        if outcome == "complete":
            self.assertEqual(code, 0)
            self.assertEqual(receipt["final_checkpoint_sha256"], probe.digest(final))
        else:
            self.assertEqual(code, 1)
            self.assertFalse(receipt["diagnostic_bounds_pass"])
            if outcome == "partial-timeout":
                self.assertEqual(receipt["final_checkpoint_sha256"], probe.digest(final))
                self.assertIn("fixed diagnostic time limit", receipt["failures"])
            else:
                self.assertNotIn("final_checkpoint_sha256", receipt)
                self.assertIn("expected final checkpoint missing or empty", receipt["failures"])
        if outcome in ("timeout", "partial-timeout"):
            self.assertFalse(receipt["completed"])

    def test_checkpoint_receipt_requires_a_new_nonempty_dump(self):
        for outcome in ("complete", "missing", "empty", "timeout", "partial-timeout", "existing"):
            with self.subTest(outcome=outcome), tempfile.TemporaryDirectory() as folder:
                self.run_probe(Path(folder), outcome)


if __name__ == "__main__":
    unittest.main()
