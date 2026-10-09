"""Reassess immutable completed original logs, without starting any CLI."""
import importlib.util
import json
from pathlib import Path
import sys
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
spec = importlib.util.spec_from_file_location("gates", HERE.parent / "run-gates.py")
gates = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gates)
output = HERE / "reassessed-original"
output.mkdir(exist_ok=True)
runs = json.loads((HERE.parent / "results.json").read_text())["runs"]
gates.assess(runs, output, HERE.parent)
