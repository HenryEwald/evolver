"""Fail-closed CLI observation contracts shared by probes and final assessment."""
import math
import re


# These specifically identified floor declarations have no contact vertices.
# An empty-set sentinel on any other constraint is a missing observation.
UNUSED = {name: {"constraint 1"} for name in [
    "cylinder-exact", "cylinder-levelset", "cylinder-boundary",
    "spline-tank-levelset", "spline-tank-boundary"]}


def contract(name, datafile, extra=()):
    if name.startswith("spike-"):
        return {"volume", "wall"}, set()
    expected = {"constraint " + number for number in
                re.findall(r"^constraint (\d+) .*?formula:", datafile, re.M)}
    if "boundary 1 parameters" in datafile and re.search(r"^constraint \d+ nonpositive", datafile, re.M):
        expected.add("boundary wall")
    expected.update(extra)
    if not expected:
        raise ValueError(name + ": no expected residual declarations")
    unused = UNUSED.get(name, set())
    if unused and not re.search(r"^constraint 1 formula: 0\*x\+0\*y\+1\*z=0", datafile, re.M):
        raise ValueError(name + ": unused floor declaration does not match")
    return expected, unused


def parse(text, expected_labels, unused_labels, required_steps):
    issues = []
    if not expected_labels:
        issues.append("missing residual observation contract")
    checkpoints = {}
    checkpoint_re = re.compile(r"^R6 (\w+) energy\s+(\S+)\s+volume\s+(\S+)\s+target\s+(\S+)\s+vertices\s+(\S+)\s+facets\s+(\S+)\s*$", re.M)
    if len(re.findall(r"^R6 \w+ energy", text, re.M)) != len(checkpoint_re.findall(text)):
        issues.append("malformed checkpoint record")
    for match in checkpoint_re.finditer(text):
        step, energy, volume, target, vertices, facets = match.groups()
        if step in checkpoints:
            issues.append("duplicate checkpoint " + step)
        try:
            values = dict(energy=float(energy), volume=float(volume), target=float(target),
                          vertices=int(vertices), facets=int(facets))
            if not all(math.isfinite(values[k]) for k in ["energy", "volume", "target"]):
                raise ValueError("nonfinite checkpoint")
            if values["vertices"] <= 0 or values["facets"] <= 0:
                raise ValueError("empty mesh checkpoint")
            checkpoints[step] = values
        except (ValueError, OverflowError):
            issues.append("invalid checkpoint " + step)
    for step in required_steps:
        if step not in checkpoints:
            issues.append("missing checkpoint " + step)
    residuals = {}
    empty = []
    records = re.findall(r"^R6 (.*?) residual (\S+)\s*$", text, re.M)
    if len(re.findall(r"^R6 .*? residual", text, re.M)) != len(records):
        issues.append("malformed residual record")
    for label, token in records:
        if label in residuals:
            issues.append("duplicate residual " + label)
        try:
            value = float(token)
            if not math.isfinite(value):
                raise ValueError("nonfinite residual")
            if value == -1e38 and label in unused_labels:
                empty.append(label)
                residuals[label] = None
            elif value < 0:
                raise ValueError("negative/undeclared empty residual")
            else:
                residuals[label] = value
        except (ValueError, OverflowError):
            issues.append("invalid residual " + label + "=" + token)
    for label in expected_labels:
        if label not in residuals:
            issues.append("missing residual " + label)
    for label in residuals:
        if label not in expected_labels:
            issues.append("unexpected residual " + label)
    errors = re.findall(r"\bERROR\s+\d+\s*:[^\r\n]*|syntax error", text, re.I)
    if errors:
        issues.append("engine ERROR record")
    return dict(checkpoints=checkpoints, residuals=residuals,
                empty_constraint_aggregates=empty, errors=errors,
                warnings=len(re.findall(r"WARNING(?: \d+:|!)", text)),
                observation_issues=issues, observations_valid=not issues)


def residual_gate(observation, tolerance):
    if not observation["observations_valid"] or "final" not in observation["checkpoints"]:
        return False
    final = observation["checkpoints"]["final"]
    return (abs(final["volume"] - final["target"]) <= tolerance
            and all(value is None or value <= tolerance
                    for value in observation["residuals"].values()))
