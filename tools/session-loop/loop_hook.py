#!/usr/bin/env python3
"""Hooks for sessions started by loop.py (passed with --settings, so ordinary
interactive sessions never load them).

Events:
  SessionStart  inject the loop protocol, the current handoff and the budgets.
  PostToolUse   when a budget crosses its soft or hard threshold, inject one
                WIND DOWN notice per level.
  PreToolUse    at the hard level, allow only reads, edits inside the campaign
                folder and git commands, so the session can only hand off.
  Stop          keep the session working while budgets allow; when it does
                stop, require an updated handoff and a clean index.

The driver publishes budgets in $LOOP_STATE_DIR/live.json and the session
facts in $LOOP_STATE_DIR/session.json. This script keeps its own counters in
$LOOP_STATE_DIR/hook.json. It never fails the session: any internal error
exits 0 with no output.
"""
import json
import os
import re
import subprocess
import sys
import time

STATE = os.environ.get("LOOP_STATE_DIR")
STATUS_RE = re.compile(r"^STATUS:\s*([A-Z]+)", re.M)
READ_TOOLS = {"Read", "Glob", "Grep", "TodoWrite", "ToolSearch", "LS"}
EDIT_TOOLS = {"Edit", "Write", "MultiEdit", "NotebookEdit"}
SHELL_TOOLS = {"Bash", "PowerShell"}


def load(name, default=None):
    try:
        with open(os.path.join(STATE, name), encoding="utf-8-sig") as f:
            return json.load(f)
    except (OSError, ValueError):
        return default


def save(name, obj):
    path = os.path.join(STATE, name)
    tmp = "%s.%d.tmp" % (path, os.getpid())
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(obj, f)
    for _ in range(40):
        try:
            os.replace(tmp, path)
            return
        except PermissionError:
            time.sleep(0.05)


def emit(obj):
    sys.stdout.write(json.dumps(obj))


def pct(x):
    return "%d%%" % round((x or 0) * 100)


def level(sess, live):
    """0 normal, 1 soft wind-down, 2 hard wind-down; plus the reasons."""
    th = sess.get("thresholds", {})
    lvl, why = 0, []
    cf = live.get("context_frac") or 0
    if cf >= th.get("context_soft", 0.55):
        lvl = 2 if cf >= th.get("context_hard", 0.72) else 1
        why.append("context %s of window" % pct(cf))
    now = time.time()
    for name, w in ((live.get("limits") or {}).get("windows") or {}).items():
        reset = w.get("resetsAt") or 0
        if reset and reset < now:
            continue
        u = w.get("utilization")
        short = name.startswith("five_hour")
        soft = th.get("five_hour_soft" if short else "seven_day_soft", 0.88)
        hard = th.get("five_hour_hard" if short else "seven_day_hard", 0.96)
        label = "%s usage %s" % (name.replace("_", "-"), "?" if u is None else pct(u))
        if w.get("status") == "rejected" or (u is not None and u >= hard):
            lvl = 2
            why.append(label)
        elif u is not None and u >= soft:
            lvl = max(lvl, 1)
            why.append(label)
    if live.get("hard_since"):
        lvl = 2
        if not why:
            why.append("session time budget spent")
    elif live.get("time_soft"):
        lvl = max(lvl, 1)
        why.append("session time budget at 85%")
    if os.path.exists(sess.get("stop_file", "")):
        lvl = max(lvl, 1)
        why.append("operator asked the loop to stop")
    return lvl, why


def budgets(live):
    parts = ["context %s (%s tokens)" % (pct(live.get("context_frac")),
                                          live.get("context_tokens", 0))]
    for name, w in sorted(((live.get("limits") or {}).get("windows") or {}).items()):
        parts.append("%s %s" % (name, "?" if w.get("utilization") is None
                                else pct(w.get("utilization"))))
    return ", ".join(parts)


def handoff_text(sess):
    try:
        with open(sess["handoff"], encoding="utf-8-sig") as f:
            return f.read()
    except (OSError, KeyError):
        return ""


def handoff_updated(sess, since):
    try:
        return os.path.getmtime(sess["handoff"]) > since
    except (OSError, KeyError):
        return False


def handoff_status(sess):
    m = STATUS_RE.search(handoff_text(sess))
    return m.group(1) if m else "UNKNOWN"


def index_dirty(sess):
    try:
        out = subprocess.run(["git", "-C", sess["workdir"], "status", "--porcelain",
                              "--untracked-files=no"], capture_output=True, text=True,
                             timeout=30).stdout
        return [l for l in out.splitlines() if l.strip()]
    except (OSError, subprocess.SubprocessError, KeyError):
        return []


WIND_SOFT = (
    "LOOP WIND DOWN (soft): {why}. Budgets: {budgets}. Do not start new work. "
    "Finish the current atomic step or revert it, run only the checks that step "
    "needs, commit on the loop branch, update the campaign ledger, then rewrite "
    "{handoff} per its template (STATUS: CONTINUE unless the campaign is done or "
    "blocked) so the next session can resume cold. Then end your turn.")
WIND_HARD = (
    "LOOP WIND DOWN (hard): {why}. Budgets: {budgets}. Stop all other work now. "
    "Only reads, edits inside the campaign folder and git commands are allowed. "
    "Commit or stash finished work, rewrite {handoff} (note anything left "
    "uncommitted), then end your turn. The driver kills the session soon.")


def on_session_start(sess, live):
    text = handoff_text(sess)
    if len(text) > 16000:
        text = text[:16000] + "\n[... handoff truncated; read the file ...]"
    sys.stdout.write(
        "AUTONOMOUS LOOP SESSION %s. No human is watching this session: never ask "
        "questions, never wait for input. Budgets now: %s. Loop hooks will post a "
        "LOOP WIND DOWN notice when you must hand off; until then keep working through "
        "the campaign queue. Ending your turn early is refused while budgets remain.\n\n"
        "Current handoff (%s):\n-----\n%s\n-----\n"
        % (sess.get("session"), budgets(live), sess.get("handoff"), text))


def on_post_tool(sess, live, hk):
    lvl, why = level(sess, live)
    if lvl <= hk.get("announced", 0):
        return
    hk["announced"] = lvl
    hk.setdefault("wind_at", time.time())
    tpl = WIND_HARD if lvl == 2 else WIND_SOFT
    emit({"hookSpecificOutput": {
        "hookEventName": "PostToolUse",
        "additionalContext": tpl.format(why="; ".join(why), budgets=budgets(live),
                                        handoff=sess.get("handoff"))}})


def inside(path, root):
    try:
        p = os.path.normcase(os.path.abspath(path))
        r = os.path.normcase(os.path.abspath(root))
        return p == r or p.startswith(r + os.sep)
    except (TypeError, ValueError):
        return False


def on_pre_tool(sess, live, data):
    lvl, why = level(sess, live)
    if lvl < 2:
        return
    tool = data.get("tool_name", "")
    ti = data.get("tool_input") or {}
    ok = tool in READ_TOOLS
    if tool in EDIT_TOOLS:
        ok = inside(ti.get("file_path") or ti.get("notebook_path") or "", sess.get("campaign_dir", ""))
    if tool in SHELL_TOOLS:
        cmd = (ti.get("command") or "").strip()
        ok = bool(re.match(r"^(cd\s+\S+\s*(&&|;)\s*)?git\s", cmd)) and not re.search(
            r"\bgit\s+push\b|--force|\breset\s+--hard\b|\bclean\s+-", cmd)
    if not ok:
        emit({"hookSpecificOutput": {
            "hookEventName": "PreToolUse",
            "permissionDecision": "deny",
            "permissionDecisionReason":
                "LOOP WIND DOWN (hard): %s. Only reads, campaign-folder edits and git are "
                "allowed now. Write the handoff and end your turn." % "; ".join(why)}})


def on_stop(sess, live, hk):
    lvl, why = level(sess, live)
    started = sess.get("started", 0)
    status = handoff_status(sess)
    updated = handoff_updated(sess, started)
    dirty = index_dirty(sess)

    def block(reason):
        emit({"decision": "block", "reason": reason})

    # Ending for good (done or blocked) or winding down: handoff and index first.
    if lvl >= 1 or status in ("DONE", "BLOCKED"):
        need_after = hk.get("wind_at", started) if lvl >= 1 else started
        if not handoff_updated(sess, need_after) and hk.get("handoff_blocks", 0) < 3:
            hk["handoff_blocks"] = hk.get("handoff_blocks", 0) + 1
            return block("Before ending, rewrite %s per its template with this session's "
                         "results and the exact next steps." % sess.get("handoff"))
        if dirty and hk.get("dirty_blocks", 0) < 2:
            hk["dirty_blocks"] = hk.get("dirty_blocks", 0) + 1
            return block("Tracked files have uncommitted changes (%s). Commit finished work "
                         "on the loop branch or revert unfinished work, and say which in the "
                         "handoff. Then end your turn." % ", ".join(dirty[:8]))
        return

    # Budgets remain: keep the session productive.
    limit = sess.get("thresholds", {}).get("max_stop_blocks", 40)
    if hk.get("continue_blocks", 0) < limit:
        hk["continue_blocks"] = hk.get("continue_blocks", 0) + 1
        return block(
            "Budgets remain (%s), so this session continues. Commit what is finished, "
            "keep the ledger current, and take the next item from the handoff queue or "
            "the campaign charter. If the campaign is complete, set STATUS: DONE in the "
            "handoff; if every remaining item needs a human, set STATUS: BLOCKED with the "
            "exact request. (continuation %d of %d)"
            % (budgets(live), hk["continue_blocks"], limit))
    if not updated and hk.get("handoff_blocks", 0) < 3:
        hk["handoff_blocks"] = hk.get("handoff_blocks", 0) + 1
        return block("Continuation limit reached. Rewrite %s per its template, commit, "
                     "then end your turn." % sess.get("handoff"))


def main():
    if not STATE:
        return
    data = json.load(sys.stdin)
    sess = load("session.json", {}) or {}
    live = load("live.json", {}) or {}
    hk = load("hook.json", {}) or {}
    if hk.get("session_id") != data.get("session_id"):
        hk = {"session_id": data.get("session_id")}
    ev = data.get("hook_event_name")
    if ev == "SessionStart":
        on_session_start(sess, live)
    elif ev == "PostToolUse":
        on_post_tool(sess, live, hk)
    elif ev == "PreToolUse":
        on_pre_tool(sess, live, data)
    elif ev == "Stop":
        on_stop(sess, live, hk)
    if ev in ("PostToolUse", "Stop"):
        save("hook.json", hk)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:  # never break the session
        try:
            with open(os.path.join(STATE or ".", "hook-errors.log"), "a", encoding="utf-8") as f:
                f.write("%s %r\n" % (time.strftime("%Y-%m-%d %H:%M:%S"), exc))
        except OSError:
            pass
    sys.exit(0)
