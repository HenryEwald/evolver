#!/usr/bin/env python3
"""Session loop driver for long Claude Code campaigns.

Runs headless Claude Code sessions (claude -p, stream-json) one after another
against a campaign directory that holds a charter (GOAL.md), a handoff file
(HANDOFF.md) and a ledger. Each session starts with a fresh context, reads the
handoff, works, rewrites the handoff and exits. The loop then starts the next
session.

The driver watches two budgets while a session runs:

* context: the main thread's prompt size, from each assistant message's usage;
* usage limits: the rate_limit_event messages in the stream, which carry the
  utilization and reset time of the five-hour and seven-day windows.

It publishes both to <state>/live.json. The hooks in loop_hook.py read that file
and tell the session to wind down (soft) or restrict it to handoff and git work
(hard). If a session keeps running past the hard grace period, the driver kills
its process tree. Between sessions the driver waits until the usage windows have
room again, sleeping until the reported reset time when they do not.

Usage (repository root):
    py -3 tools/session-loop/loop.py --campaign tools/session-loop/campaigns/gui-qa
    ... --once        run one session, then exit
    ... --dry-run     print the session command and prompt, run nothing
    ... --status      print the loop state and the latest limits
    ... --probe       refresh the limits with a tiny Haiku call and print them

Create <state>/STOP to end the loop: the running session is told to wind down
and no new session starts.
"""
import argparse
import datetime
import glob
import json
import os
import re
import subprocess
import sys
import threading
import time
import uuid

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

DEFAULTS = {
    "name": "campaign",
    "workdir": ".",
    "campaign_dir": "planning/campaign",
    "handoff": "HANDOFF.md",
    "prompt_file": "prompt.md",
    "model": "opus",
    "effort": None,
    "permission_mode": "auto",
    "claude_exe": None,
    "max_sessions": 0,
    "session_max_minutes": 300,
    "context_window_tokens": 200000,
    "context_soft": 0.55,
    "context_hard": 0.72,
    "five_hour_soft": 0.88,
    "five_hour_hard": 0.96,
    "seven_day_soft": 0.85,
    "seven_day_hard": 0.92,
    "start_below_five_hour": 0.80,
    "start_below_seven_day": 0.82,
    "hard_grace_minutes": 12,
    "max_stop_blocks": 40,
    "pause_between_sessions_seconds": 60,
    "max_consecutive_failures": 5,
    "keep_run_logs": 40,
    "probe_max_age_minutes": 10,
    "prevent_sleep": True,
    # Lean start: every item below shrinks the context a session starts with.
    # mcp_config None = no MCP servers at all (claude.ai connectors included);
    # a list of JSON files loads only those. setting_sources drops user
    # settings, so user plugins, hooks and env do not load (the loop hooks come
    # through --settings and still apply). tools None = all built-in tools.
    "mcp_config": None,
    "setting_sources": "project,local",
    "disable_slash_commands": True,
    "tools": None,
    "drop_env": ["CLAUDE_CODE_PLUGIN_DIRS", "CLAUDE_DEBUG"],
    "extra_args": [],
}

STATUS_RE = re.compile(r"^STATUS:\s*([A-Z]+)", re.M)


# ---------------------------------------------------------------- utilities

def stamp(t=None):
    return datetime.datetime.fromtimestamp(t or time.time()).strftime("%Y-%m-%d %H:%M:%S")


def load_json(path, default=None):
    try:
        with open(path, encoding="utf-8-sig") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def write_json(path, obj):
    tmp = "%s.%d.tmp" % (path, os.getpid())
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=2)
    for _ in range(50):
        try:
            os.replace(tmp, path)
            return
        except PermissionError:  # a hook is reading it on Windows
            time.sleep(0.05)
    os.replace(tmp, path)


class Log:
    def __init__(self, path):
        self.path = path

    def __call__(self, text):
        line = "[%s] %s" % (stamp(), text)
        print(line, flush=True)
        with open(self.path, "a", encoding="utf-8") as f:
            f.write(line + "\n")


def version_key(path):
    m = re.search(r"(\d+)\.(\d+)\.(\d+)", path)
    return tuple(int(x) for x in m.groups()) if m else (0, 0, 0)


def find_claude(configured):
    """Newest Claude Code binary: config, VS Code extension, ~/.local/bin, PATH."""
    if configured:
        return configured
    home = os.path.expanduser("~")
    found = []
    for pat in (os.path.join(home, ".vscode", "extensions", "anthropic.claude-code-*",
                             "resources", "native-binary", "claude.exe"),
                os.path.join(home, ".vscode", "extensions", "anthropic.claude-code-*",
                             "resources", "native-binary", "claude")):
        found += glob.glob(pat)
    best = None
    if found:
        best = max(found, key=version_key)
    for extra in (os.path.join(home, ".local", "bin", "claude.exe"),
                  os.path.join(home, ".local", "bin", "claude")):
        if os.path.exists(extra):
            v = cli_version(extra)
            if best is None or v > cli_version(best):
                best = extra
    if best:
        return best
    from shutil import which
    return which("claude") or which("claude.exe")


_versions = {}


def cli_version(exe):
    if exe not in _versions:
        try:
            out = subprocess.run([exe, "--version"], capture_output=True, text=True,
                                 timeout=60).stdout
            _versions[exe] = version_key(out)
        except (OSError, subprocess.SubprocessError):
            _versions[exe] = (0, 0, 0)
    return _versions[exe]


def child_env(extra, drop=()):
    env = dict(os.environ)
    # A loop started from inside a Claude Code session must not look nested.
    for k in ("CLAUDECODE", "CLAUDE_CODE_ENTRYPOINT", "CLAUDE_CODE_SSE_PORT") + tuple(drop):
        env.pop(k, None)
    env.update(extra)
    return env


def kill_tree(proc):
    if proc.poll() is not None:
        return
    if os.name == "nt":
        subprocess.run(["taskkill", "/PID", str(proc.pid), "/T", "/F"],
                       capture_output=True)
    else:
        proc.kill()


def keep_awake(on):
    if os.name != "nt":
        return
    try:
        import ctypes
        ES_CONTINUOUS, ES_SYSTEM_REQUIRED = 0x80000000, 0x00000001
        flags = ES_CONTINUOUS | (ES_SYSTEM_REQUIRED if on else 0)
        ctypes.windll.kernel32.SetThreadExecutionState(flags)
    except Exception:
        pass


# ------------------------------------------------------------ rate limits

def windows_from_event(info):
    """{'five_hour': {'utilization': u, 'resetsAt': t, 'status': s}, ...}"""
    wins = {}
    for name, w in (info.get("unifiedWindows") or {}).items():
        if isinstance(w, dict):
            wins[name] = {"utilization": w.get("utilization"),
                          "resetsAt": w.get("resetsAt"),
                          "status": w.get("status")}
    if not wins and info.get("rateLimitType"):
        wins[info["rateLimitType"]] = {"utilization": info.get("utilization"),
                                       "resetsAt": info.get("resetsAt"),
                                       "status": info.get("status")}
    return wins


def window_limits(cfg, name, kind):
    """Threshold for a window. kind: soft, hard or start."""
    short = name.startswith("five_hour")
    if kind == "start":
        return cfg["start_below_five_hour"] if short else cfg["start_below_seven_day"]
    return cfg["five_hour_%s" % kind] if short else cfg["seven_day_%s" % kind]


def blocking_window(cfg, limits, kind):
    """(name, resetsAt) of the window that is over its threshold, or None.
    A window whose reset time has passed no longer counts."""
    worst = None
    t = time.time()
    for name, w in (limits or {}).get("windows", {}).items():
        reset = w.get("resetsAt") or 0
        if reset and reset < t:
            continue
        util = w.get("utilization")
        over = w.get("status") == "rejected" or (
            util is not None and util >= window_limits(cfg, name, kind))
        if over and (worst is None or reset > worst[1]):
            worst = (name, reset)
    return worst


# ------------------------------------------------------------------ driver

class Loop:
    def __init__(self, args):
        self.campaign_src = os.path.abspath(args.campaign)
        cfg = dict(DEFAULTS)
        cfg.update(load_json(os.path.join(self.campaign_src, "config.json"), {}) or {})
        self.cfg = cfg
        self.workdir = os.path.abspath(os.path.join(REPO, cfg["workdir"]))
        self.campaign_dir = os.path.join(self.workdir, cfg["campaign_dir"])
        self.handoff = os.path.join(self.campaign_dir, cfg["handoff"])
        self.state_dir = os.path.join(HERE, "state", cfg["name"])
        self.runs_dir = os.path.join(self.state_dir, "runs")
        os.makedirs(self.runs_dir, exist_ok=True)
        self.state_path = os.path.join(self.state_dir, "state.json")
        self.live_path = os.path.join(self.state_dir, "live.json")
        self.session_path = os.path.join(self.state_dir, "session.json")
        self.stop_path = os.path.join(self.state_dir, "STOP")
        self.lock_path = os.path.join(self.state_dir, "loop.lock")
        self.log = Log(os.path.join(self.state_dir, "driver.log"))
        self.state = load_json(self.state_path, {}) or {}
        self.state.setdefault("sessions", 0)
        self.state.setdefault("history", [])
        self.exe = None

    # ------------------------------------------------------------ state io
    def save(self):
        write_json(self.state_path, self.state)

    def handoff_status(self):
        try:
            with open(self.handoff, encoding="utf-8-sig") as f:
                m = STATUS_RE.search(f.read())
            return m.group(1) if m else "UNKNOWN"
        except OSError:
            return "MISSING"

    def record_limits(self, wins):
        if not wins:
            return
        lim = self.state.setdefault("limits", {"windows": {}})
        lim["windows"].update(wins)
        lim["updated"] = time.time()

    # ------------------------------------------------------------- lock
    def acquire(self):
        info = load_json(self.lock_path)
        if info and pid_alive(info.get("pid")):
            raise SystemExit("another loop (pid %s) holds %s" % (info["pid"], self.lock_path))
        write_json(self.lock_path, {"pid": os.getpid(), "since": stamp()})

    def release(self):
        try:
            os.remove(self.lock_path)
        except OSError:
            pass

    # ------------------------------------------------------------- probe
    def probe(self):
        """Tiny Haiku call that only reads the rate_limit_event."""
        cmd = [self.exe, "-p", "Reply with OK.", "--model", "haiku", "--tools", "",
               "--output-format", "stream-json", "--verbose",
               "--no-session-persistence", "--setting-sources", "project"]
        try:
            p = subprocess.run(cmd, cwd=self.state_dir, capture_output=True, text=True,
                               encoding="utf-8", errors="replace", timeout=180,
                               env=child_env({}))
        except (OSError, subprocess.SubprocessError) as e:
            self.log("probe failed: %s" % e)
            return False
        got = False
        for line in p.stdout.splitlines():
            try:
                ev = json.loads(line)
            except ValueError:
                continue
            if ev.get("type") == "rate_limit_event":
                self.record_limits(windows_from_event(ev.get("rate_limit_info") or {}))
                got = True
        self.save()
        if not got:
            self.log("probe saw no rate_limit_event (exit %s): %s"
                     % (p.returncode, (p.stdout + p.stderr)[-300:].strip()))
        return got

    def describe_limits(self):
        lim = self.state.get("limits") or {}
        parts = []
        for name, w in sorted(lim.get("windows", {}).items()):
            u = w.get("utilization")
            parts.append("%s %s%% (resets %s)" % (
                name, "?" if u is None else round(u * 100), stamp(w["resetsAt"])
                if w.get("resetsAt") else "?"))
        return ", ".join(parts) or "unknown"

    def stopped(self):
        return os.path.exists(self.stop_path)

    def sleep_until(self, t, why):
        self.log("waiting until %s: %s" % (stamp(t), why))
        while time.time() < t:
            if self.stopped():
                return False
            time.sleep(min(60, max(1, t - time.time())))
        return True

    def wait_for_capacity(self):
        cfg = self.cfg
        while not self.stopped():
            lim = self.state.get("limits")
            fresh = lim and time.time() - lim.get("updated", 0) < cfg["probe_max_age_minutes"] * 60
            if not fresh:
                if not self.probe():
                    if not self.sleep_until(time.time() + 900, "no limit data; retrying probe"):
                        return False
                    continue
            block = blocking_window(cfg, self.state.get("limits"), "start")
            if not block:
                self.log("capacity ok: " + self.describe_limits())
                return True
            name, reset = block
            reset = reset or time.time() + 1800
            if not self.sleep_until(reset + 120, "%s window over start threshold; %s"
                                    % (name, self.describe_limits())):
                return False
            self.state["limits"]["updated"] = 0  # force a fresh probe after the reset
        return False

    # ------------------------------------------------------------- session
    def settings_file(self):
        hook = os.path.join(HERE, "loop_hook.py").replace("\\", "/")
        py = sys.executable.replace("\\", "/")
        command = '"%s" "%s"' % (py, hook)

        def entry(matcher=None):
            e = {"hooks": [{"type": "command", "command": command, "timeout": 60}]}
            if matcher is not None:
                e["matcher"] = matcher
            return [e]

        settings = {"hooks": {
            "SessionStart": entry(),
            "PreToolUse": entry("*"),
            "PostToolUse": entry("*"),
            "Stop": entry(),
        }}
        path = os.path.join(self.state_dir, "loop-settings.json")
        write_json(path, settings)
        return path

    def prompt(self, n):
        with open(os.path.join(self.campaign_src, self.cfg["prompt_file"]), encoding="utf-8") as f:
            text = f.read()
        rel = os.path.relpath(self.campaign_dir, self.workdir).replace("\\", "/")
        return (text.replace("{session}", str(n))
                    .replace("{campaign_dir}", rel)
                    .replace("{handoff}", rel + "/" + self.cfg["handoff"])
                    .replace("{workdir}", self.workdir.replace("\\", "/")))

    def command(self, n, sid):
        cfg = self.cfg
        cmd = [self.exe, "-p", "--output-format", "stream-json", "--verbose",
               "--model", cfg["model"], "--permission-mode", cfg["permission_mode"],
               "--settings", self.settings_file(), "--session-id", sid,
               "-n", "%s-%03d" % (cfg["name"], n)]
        if cfg.get("effort"):
            cmd += ["--effort", cfg["effort"]]
        mcp = cfg.get("mcp_config")
        if mcp is None:
            empty = os.path.join(self.state_dir, "mcp-none.json")
            write_json(empty, {"mcpServers": {}})
            mcp = [empty]
        if mcp != "inherit":
            cmd += ["--strict-mcp-config", "--mcp-config"] + [
                os.path.abspath(os.path.join(REPO, m)) for m in mcp]
        if cfg.get("setting_sources"):
            cmd += ["--setting-sources", cfg["setting_sources"]]
        if cfg.get("disable_slash_commands"):
            cmd += ["--disable-slash-commands"]
        if cfg.get("tools"):
            cmd += ["--tools", ",".join(cfg["tools"])]
        return cmd + list(cfg.get("extra_args") or [])

    def thresholds(self):
        keys = ("context_window_tokens", "context_soft", "context_hard", "five_hour_soft",
                "five_hour_hard", "seven_day_soft", "seven_day_hard", "max_stop_blocks")
        return {k: self.cfg[k] for k in keys}

    def run_session(self, dry_run=False):
        cfg = self.cfg
        n = self.state["sessions"] + 1
        sid = str(uuid.uuid4())
        cmd = self.command(n, sid)
        prompt = self.prompt(n)
        if dry_run:
            print("workdir:", self.workdir)
            print("command:", subprocess.list2cmdline(cmd))
            print("----- prompt (stdin) -----\n" + prompt)
            return "dry-run"
        try:
            hm = os.path.getmtime(self.handoff)
        except OSError:
            hm = 0
        started = time.time()
        write_json(self.session_path, {
            "session": n, "session_id": sid, "started": started,
            "workdir": self.workdir, "campaign_dir": self.campaign_dir,
            "handoff": self.handoff, "handoff_mtime_at_start": hm,
            "stop_file": self.stop_path, "thresholds": self.thresholds(),
        })
        live = {"session": n, "context_tokens": 0, "context_frac": 0.0,
                "limits": self.state.get("limits", {}), "time_soft": False,
                "hard_since": None, "updated": started}
        write_json(self.live_path, live)
        raw = os.path.join(self.runs_dir, "session-%03d.jsonl" % n)
        err = os.path.join(self.runs_dir, "session-%03d.stderr.txt" % n)
        self.log("session %d start (%s) in %s" % (n, sid, self.workdir))
        self.state["sessions"] = n
        self.save()

        result = {}
        lock = threading.Lock()
        flags = {"rejected": False}

        def reader(stream):
            with open(raw, "w", encoding="utf-8") as out:
                for line in stream:
                    out.write(line)
                    out.flush()
                    try:
                        ev = json.loads(line)
                    except ValueError:
                        continue
                    t = ev.get("type")
                    with lock:
                        if t == "assistant" and not ev.get("parent_tool_use_id"):
                            u = (ev.get("message") or {}).get("usage") or {}
                            tok = (u.get("input_tokens", 0) + u.get("cache_read_input_tokens", 0)
                                   + u.get("cache_creation_input_tokens", 0))
                            if tok:
                                if not live.get("first_context"):
                                    live["first_context"] = tok
                                    self.log("session %d starting context %d tokens" % (n, tok))
                                live["context_tokens"] = tok
                                live["context_frac"] = tok / float(cfg["context_window_tokens"])
                                publish()
                        elif t == "rate_limit_event":
                            info = ev.get("rate_limit_info") or {}
                            wins = windows_from_event(info)
                            self.record_limits(wins)
                            live["limits"] = self.state["limits"]
                            if info.get("status") == "rejected":
                                flags["rejected"] = True
                            publish()
                        elif t == "result":
                            # A plugin's synthetic command adds a second result with
                            # num_turns 0; keep the session's own result.
                            if not result or ev.get("num_turns"):
                                result.update(ev)

        def publish():
            hard = (live["context_frac"] >= cfg["context_hard"]
                    or blocking_window(cfg, live["limits"], "hard") is not None)
            if hard and not live["hard_since"]:
                live["hard_since"] = time.time()
                self.log("session %d hard wind-down: context %d%%, %s"
                         % (n, live["context_frac"] * 100, self.describe_limits()))
            live["updated"] = time.time()
            write_json(self.live_path, live)

        with open(err, "w", encoding="utf-8") as errf:
            proc = subprocess.Popen(
                cmd, cwd=self.workdir, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                stderr=errf, text=True, encoding="utf-8", errors="replace",
                env=child_env({"LOOP_STATE_DIR": self.state_dir}, cfg.get("drop_env") or ()),
                creationflags=getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0))
            th = threading.Thread(target=reader, args=(proc.stdout,), daemon=True)
            th.start()
            proc.stdin.write(prompt)
            proc.stdin.close()
            outcome = None
            soft_time = started + cfg["session_max_minutes"] * 60 * 0.85
            hard_time = started + cfg["session_max_minutes"] * 60
            while proc.poll() is None:
                time.sleep(5)
                t = time.time()
                with lock:
                    if t > soft_time and not live["time_soft"]:
                        live["time_soft"] = True
                        self.log("session %d reached 85%% of its time budget" % n)
                        publish()
                    if t > hard_time and not live["hard_since"]:
                        live["hard_since"] = t
                        publish()
                    hs = live["hard_since"]
                    rejected = flags["rejected"]
                if outcome:
                    continue  # kill already sent; wait for the exit
                if hs and t - hs > cfg["hard_grace_minutes"] * 60:
                    outcome = "killed"
                    self.log("session %d past hard grace; killing" % n)
                    kill_tree(proc)
                elif rejected and t - (hs or t) > 120:
                    outcome = "limit"
                    self.log("session %d rejected by usage limit; killing" % n)
                    kill_tree(proc)
            th.join(timeout=30)

        text = str(result.get("result") or "")
        if outcome is None:
            limit_text = re.search(r"usage limit|limit reached|rate.?limit", text, re.I)
            if flags["rejected"] or (limit_text and result.get("is_error")):
                outcome = "limit"
            elif result and not result.get("is_error"):
                outcome = "ok"
            else:
                outcome = "error"
        minutes = (time.time() - started) / 60
        status = self.handoff_status()
        try:
            updated = os.path.getmtime(self.handoff) > hm
        except OSError:
            updated = False
        entry = {"session": n, "session_id": sid, "start": stamp(started),
                 "minutes": round(minutes, 1), "outcome": outcome, "exit": proc.returncode,
                 "turns": result.get("num_turns"), "cost_usd": result.get("total_cost_usd"),
                 "first_context": live.get("first_context"),
                 "peak_context": live["context_tokens"], "handoff_updated": updated,
                 "handoff_status": status}
        self.state["history"].append(entry)
        self.state["history"] = self.state["history"][-200:]
        self.save()
        self.log("session %d end: %s, %.0f min, handoff %s (%s), limits %s"
                 % (n, outcome, minutes, "updated" if updated else "NOT updated", status,
                    self.describe_limits()))
        if outcome == "error":
            self.log("session %d result: %s | stderr tail: %s"
                     % (n, text[-400:], tail(err, 400)))
        self.prune_runs()
        return outcome

    def prune_runs(self):
        files = sorted(glob.glob(os.path.join(self.runs_dir, "session-*")))
        keep = self.cfg["keep_run_logs"] * 2
        for f in files[:-keep] if len(files) > keep else []:
            try:
                os.remove(f)
            except OSError:
                pass

    # ------------------------------------------------------------- main
    def run(self, args):
        self.exe = find_claude(self.cfg.get("claude_exe"))
        if not self.exe:
            raise SystemExit("claude executable not found; set claude_exe in config.json")
        if args.status:
            print(json.dumps({"exe": self.exe, "workdir": self.workdir,
                              "handoff_status": self.handoff_status(),
                              "limits": self.describe_limits(),
                              "sessions": self.state["sessions"],
                              "last": self.state["history"][-5:]}, indent=2))
            return 0
        if args.probe:
            self.probe()
            print(self.describe_limits())
            return 0
        if not os.path.isdir(self.workdir):
            raise SystemExit("workdir %s does not exist; run the campaign setup first" % self.workdir)
        if not os.path.exists(self.handoff):
            raise SystemExit("handoff %s does not exist; run the campaign setup first" % self.handoff)
        if args.dry_run:
            self.run_session(dry_run=True)
            return 0
        self.acquire()
        if self.cfg["prevent_sleep"]:
            keep_awake(True)
        self.log("loop start: %s, claude %s, workdir %s"
                 % (self.cfg["name"], self.exe, self.workdir))
        failures = 0
        ran = 0
        try:
            while True:
                if self.stopped():
                    self.log("STOP file present; loop ends")
                    break
                status = self.handoff_status()
                if status in ("DONE", "BLOCKED"):
                    self.log("handoff STATUS: %s; loop ends" % status)
                    break
                if self.cfg["max_sessions"] and ran >= self.cfg["max_sessions"]:
                    self.log("max_sessions reached; loop ends")
                    break
                if not self.wait_for_capacity():
                    break
                outcome = self.run_session()
                ran += 1
                if outcome in ("ok", "killed", "limit"):
                    failures = 0 if outcome != "killed" else failures
                else:
                    failures += 1
                    if failures >= self.cfg["max_consecutive_failures"]:
                        self.log("%d consecutive failed sessions; loop ends" % failures)
                        break
                if args.once:
                    break
                pause = self.cfg["pause_between_sessions_seconds"] * (2 ** failures if failures else 1)
                if not self.sleep_until(time.time() + min(pause, 3600), "pause between sessions"):
                    break
        except KeyboardInterrupt:
            self.log("interrupted")
        finally:
            keep_awake(False)
            self.release()
        return 0


def tail(path, n):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()[-n:].strip()
    except OSError:
        return ""


def pid_alive(pid):
    if not pid:
        return False
    if os.name == "nt":
        out = subprocess.run(["tasklist", "/FI", "PID eq %d" % pid, "/NH"],
                             capture_output=True, text=True).stdout
        return str(pid) in out
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--campaign", required=True, help="campaign folder with config.json and prompt.md")
    ap.add_argument("--once", action="store_true")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--status", action="store_true")
    ap.add_argument("--probe", action="store_true")
    args = ap.parse_args()
    return Loop(args).run(args)


if __name__ == "__main__":
    sys.exit(main())
