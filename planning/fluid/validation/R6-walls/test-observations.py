"""Mutation tests use actual complete native transcripts; no numerical reruns."""
import importlib.util
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
sys.dont_write_bytecode = True
from observations import contract, parse, residual_gate

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("gates", HERE / "run-gates.py")
gates = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gates)


class Observations(unittest.TestCase):
    def setUp(self):
        self.text = (HERE / "cylinder-boundary-first.txt").read_text()
        self.labels, self.unused = contract("cylinder-boundary", (HERE / "cylinder-boundary.fe").read_text())

    def observe(self, text):
        return parse(text, self.labels, self.unused, {"start", "solve", "settle", "final"})

    def test_complete_native_and_wrapped_checkpoint(self):
        observation = self.observe(self.text)
        self.assertTrue(observation["observations_valid"], observation["observation_issues"])
        self.assertTrue(residual_gate(observation, 1e-8))
        self.assertEqual(observation["empty_constraint_aggregates"], ["constraint 1"])

    def test_missing_nonfinite_negative_and_error_fail(self):
        mutations = [re.sub(r"^R6 boundary wall residual.*\n", "", self.text, flags=re.M),
                     self.text + "\nERROR 1258: diagnostic engine failure\n"]
        for token in ["nan", "inf", "-inf", "garbage", "-1e38", "-1", "1e-4"]:
            mutations.append(re.sub(r"(^R6 boundary wall residual )\S+", lambda m: m[1] + token, self.text, flags=re.M))
        for token in ["nan", "inf", "garbage"]:
            mutations.append(re.sub(r"(^R6 final energy )\S+", lambda m: m[1] + token, self.text, flags=re.M))
        mutations.append(self.text.replace("R6 final energy", "R6 final energy incomplete"))
        mutations.append(self.text + "\nR6 unexpected residual nan trailing\n")
        for text in mutations:
            with self.subTest(tail=text[-300:]):
                self.assertFalse(residual_gate(self.observe(text), 1e-8))

    def test_empty_unidentified_constraint_fails(self):
        self.assertFalse(parse(self.text, self.labels, set(), {"final"})["observations_valid"])
        self.assertFalse(parse(self.text, set(), set(), {"final"})["observations_valid"])

    def test_confined_domain_observations_fail_closed(self):
        spec = importlib.util.spec_from_file_location("confined", HERE / "fix-round1/run-confined.py")
        confined = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(confined)
        name = "spline-tank-boundary"
        text = (HERE / "fix-round1" / (name + "-first.txt")).read_text()
        self.assertTrue(confined.observation(name, text, confined.STEPS)["observations_valid"])
        mutations = [re.sub(r"^R6-domain final pmin.*\n", "", text, flags=re.M),
                     re.sub(r"(^R6-domain final pmin )\S+", lambda m: m[1] + "nan", text, flags=re.M),
                     re.sub(r"(^R6-domain final pmin \S+ pmax )\S+", lambda m: m[1] + "2", text, flags=re.M),
                     re.sub(r"(^R6-domain solve zmin )\S+", lambda m: m[1] + "-0.1", text, flags=re.M),
                     re.sub(r"(^R6-domain start zmin )\S+", lambda m: m[1] + "0", text, flags=re.M)]
        for mutation in mutations:
            self.assertFalse(confined.observation(name, mutation, confined.STEPS)["observations_valid"])

    def test_replay_residuals_and_errors_affect_assessment(self):
        runs = json.loads((HERE / "results.json").read_text())["runs"]
        with tempfile.TemporaryDirectory() as directory:
            directory = Path(directory)
            for name in gates.FAMILIES + ["spike-constraint", "spike-boundary"]:
                for suffix in [".fe", "-first.txt", "-replay.txt"]:
                    (directory / (name + suffix)).write_bytes((HERE / (name + suffix)).read_bytes())
            replay = directory / "cylinder-exact-replay.txt"
            text = replay.read_text()
            replay.write_text(re.sub(r"(^R6 constraint 2 residual )\S+", lambda m: m[1] + "1e-4", text, flags=re.M))
            gates.assess(runs, directory, directory)
            checks = json.loads((directory / "results.json").read_text())["checks"]
            self.assertFalse(next(c for c in checks if c["check"] == "cylinder-exact residuals")["passed"])
            replay.write_text(text + "\nERROR 1258: replay error\n")
            gates.assess(runs, directory, directory)
            checks = json.loads((directory / "results.json").read_text())["checks"]
            self.assertFalse(next(c for c in checks if c["check"] == "cylinder-exact CLI")["passed"])
            self.assertFalse(next(c for c in checks if c["check"] == "cylinder-exact vs cylinder-levelset")["passed"])


if __name__ == "__main__":
    unittest.main()
