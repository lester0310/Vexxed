#!/usr/bin/env python3
"""Build the progress dashboard, the README graphs and the README table from docs/progress/tasks.toml
and the list of functions in docs/progress/functions.

  python3 tools/generate_dashboard.py                      update everything
  python3 tools/generate_dashboard.py --decomp <folder>    also take the latest figures of Vexx Decompiled
  python3 tools/generate_dashboard.py --check              change nothing; fail if something is out of date

Writes docs/dashboard.html, docs/images/progress/*.svg, docs/progress/history.jsonl, two parts of README.md and one of docs/index.html.
Needs Python 3.11 or later and nothing else. The layout follows the dashboard of Vexx Decompiled.
"""
import argparse
import datetime
import json
import re
import sys
import tomllib
from html import escape
from pathlib import Path

import list_functions

ROOT = Path(__file__).resolve().parent.parent
TASKS = "docs/progress/tasks.toml"
HISTORY = "docs/progress/history.jsonl"
DECOMP = "docs/progress/decomp.json"
SPEED = "docs/progress/speed.jsonl"  # written by tools/compare_speed.py
DASHBOARD = "docs/dashboard.html"
IMAGES = "docs/images/progress"
README = "README.md"
SITE = "docs/index.html"  # the page that GitHub Pages shows

STATES = {"done": "Done", "doing": "In progress", "waiting": "Waiting", "todo": "To do"}
FIELDS = {"title", "status", "note", "done", "proof", "area"}
READINESS = [("code", "Code that matches the original", "bytes"), ("names", "Functions with a name", "functions"),
             ("data", "Data defined in the source", "bytes")]
THEMES = {
    "light": {"surface": "#ffffff", "border": "#dfe3eb", "text": "#191c22", "muted": "#555f70", "bar": "#e5e9f0",
              "accent": "#345f9c", "soft": "#e7efff", "done": "#43856f", "doing": "#4b83df", "waiting": "#d49b37"},
    "dark": {"surface": "#1b1e24", "border": "#343943", "text": "#e3e2e9", "muted": "#aeb5c2", "bar": "#353943",
             "accent": "#a9c7ff", "soft": "#28364d", "done": "#43856f", "doing": "#4b83df", "waiting": "#d49b37"},
}
FONT = "-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,Helvetica,Arial,sans-serif"
WIDTH = 900


def percent(part, whole):
    return 100.0 * part / whole if whole else 0.0


def shown(value):
    """One decimal. 100% always means finished, so anything less stops at 99.9%."""
    return "100%" if value >= 100 else "{:.1f}%".format(min(value, 99.9))


# ---- data ----

def load_tasks(path):
    milestones = tomllib.loads(path.read_text(encoding="utf-8")).get("milestone", [])
    problems, ids, names = [], set(), set()
    for m in milestones:
        if not all(m.get(k) for k in ("id", "title", "goal", "task")):
            problems.append("milestone {!r}: id, title, goal and at least one task are required".format(m.get("id")))
        if m.get("id") in ids:
            problems.append("milestone {!r} appears twice".format(m.get("id")))
        ids.add(m.get("id"))
        for t in m.get("task", []):
            name = "{} / {}".format(m.get("id"), t.get("title"))
            if set(t) - FIELDS:
                problems.append("{}: unknown field {}".format(name, ", ".join(sorted(set(t) - FIELDS))))
            if name in names:
                problems.append("{}: appears twice".format(name))
            names.add(name)
            if not t.get("title") or t.get("status") not in STATES:
                problems.append("{}: needs a title and a status ({})".format(name, ", ".join(STATES)))
            if t.get("status") == "waiting" and not t.get("note"):
                problems.append("{}: a waiting task needs a note that says what it waits for".format(name))
            if t.get("status") == "done":
                if not re.fullmatch(r"\d{4}-\d\d-\d\d", str(t.get("done", ""))) or not t.get("proof"):
                    problems.append("{}: a finished task needs done = \"YYYY-MM-DD\" and a proof".format(name))
            elif t.get("done") or t.get("proof"):
                problems.append("{}: only a finished task has done and proof".format(name))
    if sum(m.get("now") is True for m in milestones) > 1:
        problems.append("only one milestone can have now = true")
    if not milestones:
        problems.append("no milestones")
    if problems:
        raise ValueError("{}:\n  {}".format(path, "\n  ".join(problems)))
    return milestones


def add_areas(milestones, lists):
    """A task with an area covers its part of the list of functions: the figures come first in its note, and it is done only when nothing is open."""
    titles = {key: title for key, title, _ in list_functions.AREAS}
    tasks = [t for m in milestones for t in m["task"] if "area" in t]
    areas, problems = [t["area"] for t in tasks], []
    for t in tasks:
        if t["area"] not in titles or areas.count(t["area"]) > 1:
            problems.append("{}: the area {!r} does not exist, or has two tasks".format(t["title"], t["area"]))
            continue
        ready, *rest = list_functions.work(lists[t["area"]])
        if t["status"] == "done" and any(rest):
            problems.append("{}: cannot be done, because the list of functions still has {} open".format(t["title"], sum(rest)))
        still = ", ".join("{:,} {}".format(n, name) for n, name in zip(rest, ("partly written", "missing", "not checked")) if n)
        figures = "{:,} of {:,} functions are written or replaced{}.".format(ready, ready + sum(rest), "; " + still if still else "")
        t["note"] = " ".join([figures] + ([t["note"]] if t.get("note") else []))
    if areas:
        problems += ["the area {!r} has open functions but no task".format(key) for key in titles if key not in areas and any(list_functions.work(lists[key])[1:])]
    if problems:
        raise ValueError("{}:\n  {}".format(TASKS, "\n  ".join(problems)))


def count(tasks):
    return {state: sum(t["status"] == state for t in tasks) for state in STATES}


def function_counts(parts):
    """Of all functions that a port needs: [written or replaced, partly written, missing, not checked]"""
    return [sum(p[i] for p in parts) for i in (1, 2, 3, 4)]


def summarize(milestones):
    rows = []
    for m in milestones:
        c = count(m["task"])
        rows.append({"id": m["id"], "title": m["title"], "goal": m["goal"], "tasks": m["task"], "count": c, "total": len(m["task"])})
    # An early milestone can stay open for long, such as one that waits for a test on another system.
    unfinished = [r for r in rows if r["count"]["done"] < r["total"]]
    chosen = {m["id"] for m in milestones if m.get("now") is True}
    current = next((r for r in unfinished if r["id"] in chosen), unfinished[0] if unfinished else None)
    for r in rows:
        c = r["count"]
        r["state"] = "done" if c["done"] == r["total"] else "current" if r is current else "started" if c["done"] or c["doing"] else "next"
    every = [t for m in milestones for t in m["task"]]
    return {"rows": rows, "current": current, "count": count(every), "total": len(every)}


def read_decomp(folder):
    """The newest figures that the dashboard of Vexx Decompiled saved."""
    path = Path(folder) / "analysis-notes/dashboard-history.jsonl"
    last = read_lines(path.read_text(encoding="utf-8"))[-1]
    return {"date": last["time"][:10], "code": [last["matched_bytes"], last["total_bytes"]],
            "names": [last["functions_named"], last["functions_nameable"]], "data": last["data"]}


def read_lines(content):
    return [json.loads(line) for line in content.splitlines() if line.strip()]


def read_history(path):
    return read_lines(path.read_text(encoding="utf-8")) if path.is_file() else []


def replay(history):
    """The state of every task after the last entry, as {"milestone / task": state}."""
    states = {}
    for entry in history:
        states.update(entry["changes"])
    return {name: state for name, state in states.items() if state}


def add_to_history(history, summary, now):
    """One more entry when the state of a task changed. An entry has only the changes; null means that the task is gone."""
    before = replay(history)
    after = {"{} / {}".format(r["id"], t["title"]): t["status"] for r in summary["rows"] for t in r["tasks"]}
    changes = {name: state for name, state in after.items() if before.get(name) != state}
    changes.update({name: None for name in before if name not in after})
    return history + [{"time": now, "changes": changes}] if changes else history


# ---- pictures for the README ----

def text(x, y, value, size, color, weight=400, anchor="start"):
    return '<text x="{:.1f}" y="{:.1f}" font-size="{}" font-weight="{}" fill="{}" text-anchor="{}">{}</text>'.format(
        x, y, size, weight, color, anchor, escape(str(value)))


def rect(x, y, w, h, color, radius=0, extra=""):
    return '<rect x="{:.1f}" y="{:.1f}" width="{:.1f}" height="{:.1f}" rx="{}" fill="{}"{}/>'.format(x, y, max(0, w), max(0, h), radius, color, extra)


def bar(x, y, w, h, parts, c, key):
    out = '<clipPath id="{0}"><rect x="{1}" y="{2}" width="{3}" height="{4}" rx="{5}"/></clipPath><g clip-path="url(#{0})">'.format(key, x, y, w, h, h / 2)
    out += rect(x, y, w, h, c["bar"])
    for value, color in parts:
        if value:
            out += rect(x, y, w * value / 100 - (2 if value < 100 else 0), h, color)
        x += w * value / 100
    return out + "</g>"


def wrap(value, limit):
    lines = [""]
    for word in value.split():
        if lines[-1] and len(lines[-1]) + 1 + len(word) > limit:
            lines.append(word)
        else:
            lines[-1] = (lines[-1] + " " + word).strip()
    return lines


def picture(height, title, body, c):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" font-family="{f}"><title>{t}</title>{p}{b}</svg>\n'
            .format(w=WIDTH, h=height, f=FONT, t=escape(title), b="".join(body),
                    p=rect(.5, .5, WIDTH - 1, height - 1, c["surface"], 14, ' stroke="{}"'.format(c["border"]))))


def phase_picture(s, parts, updated, c):
    """The large figure is the share of functions, because a task counts only when all of it is finished. Without a list, it is the share of tasks."""
    done, total, now = s["count"]["done"], s["total"], s["current"]
    counts = function_counts(parts)
    needed = sum(counts)
    tasks = "{} of {} tasks of the whole port are completely done.".format(done, total)
    if needed:
        ready = shown(percent(counts[0], needed))
        head = "{:,} of {:,} functions are written or replaced.".format(counts[0], needed)
        shares = [(percent(n, needed), c[k]) for n, k in zip(counts, ("done", "doing", "waiting"))]
        legend = [(counts[0], "Written or replaced", c["done"]), (counts[1], "Partly written", c["doing"]),
                  (counts[2], "Missing", c["waiting"]), (counts[3], "Not checked", c["bar"])]
    else:
        ready, head = shown(percent(done, total)), tasks
        shares = [(percent(s["count"][k], total), c[k]) for k in ("done", "doing", "waiting")]
        legend = [(s["count"][k], STATES[k], c.get(k, c["bar"])) for k in STATES]
    label = "CURRENT MILESTONE" if now else "FINISHED"
    out = [rect(28, 24, 158, 24, c["soft"], 12), text(107, 40.5, label, 11, c["accent"], 700, "middle"),
           text(WIDTH - 28, 41, "Updated " + updated, 12, c["muted"], 400, "end"),
           text(28, 80, now["title"] if now else "Every milestone is done", 22, c["text"], 650),
           text(28, 146, ready, 58, c["text"], 750),
           text(222, 122, head, 16, c["text"], 600),
           text(222, 145, tasks if needed else "Now: " + now["goal"] if now else "The port is complete.", 15, c["muted"]),
           bar(28, 166, WIDTH - 56, 18, shares, c, "all")]
    for i, (n, label, color) in enumerate(legend):
        x, value = 28 + i * 211, "{:,}".format(n)
        out += ['<circle cx="{}" cy="207" r="4.5" fill="{}" stroke="{}"/>'.format(x + 5, color, c["muted"] if color == c["bar"] else color),
                text(x + 16, 211.5, value, 13, c["text"], 700), text(x + 22 + 8 * len(value), 211.5, label, 12, c["muted"])]
    per_row = 4
    column = (WIDTH - 56 + 12) / per_row
    for i, r in enumerate(s["rows"]):
        x, y = 28 + (i % per_row) * column, 240 + (i // per_row) * 74
        color = {"done": c["done"], "current": c["accent"], "started": c["doing"], "next": c["border"]}[r["state"]]
        out += [rect(x, y, column - 12, 3, color), text(x, y + 22, "Step {}".format(i + 1), 13, c["text"], 700),
                text(x + column - 12, y + 22, {"done": "Done", "current": "Now", "started": "Started", "next": "Next"}[r["state"]], 11,
                     c["accent"] if r["state"] == "current" else c["muted"], 700, "end"),
                *(text(x, y + 40 + 15 * k, line, 12, c["muted"]) for k, line in enumerate(wrap(r["title"], 32)))]
    height = 240 + ((len(s["rows"]) + per_row - 1) // per_row) * 74
    return picture(height, head + " " + tasks if needed else tasks, out, c)


def milestones_picture(s, parts, decomp, c):
    counts = function_counts(parts)
    out = [text(28, 42, "Milestones of the port", 17, c["text"], 700)]
    y = 74
    for i, r in enumerate(s["rows"]):
        value = percent(r["count"]["done"], r["total"])
        label = "{} / {} tasks".format(r["count"]["done"], r["total"])
        shares = [(percent(r["count"][k], r["total"]), c[k]) for k in ("done", "doing", "waiting")]
        if any(t.get("area") for t in r["tasks"]):  # its tasks are the list of functions, which says more
            value = percent(counts[0], sum(counts))
            label = "{:,} / {:,} functions, {}".format(counts[0], sum(counts), label)
            shares = [(percent(n, sum(counts)), c[k]) for n, k in zip(counts, ("done", "doing", "waiting"))]
        out += [text(28, y, "{}. {}".format(i + 1, r["title"]), 13, c["text"], 650 if r["state"] == "current" else 400),
                text(WIDTH - 90, y, label, 12, c["muted"], 400, "end"),
                text(WIDTH - 28, y + 7, "{:.0f}%".format(value if value >= 100 else min(value, 99)), 14, c["text"], 700, "end"),
                bar(28, y + 7, WIDTH - 118, 8, shares, c, "m{}".format(i))]
        y += 36
    x = 28
    for state in ("done", "doing", "waiting"):
        out += ['<circle cx="{}" cy="{}" r="4.5" fill="{}"/>'.format(x + 5, y + 2, c[state]), text(x + 16, y + 6, STATES[state], 12, c["muted"])]
        x += 110
    y += 24
    if decomp:
        out += [rect(28, y, WIDTH - 56, 1, c["border"]), text(28, y + 32, "Is the source code ready?", 17, c["text"], 700),
                text(28, y + 52, "Figures of Vexx Decompiled, {}".format(decomp["date"]), 12, c["muted"])]
        y += 82
        column = (WIDTH - 56 + 24) / 3
        for i, (key, title, unit) in enumerate(READINESS):
            x, (part, whole) = 28 + i * column, decomp[key]
            out += [text(x, y, title, 13, c["text"]), text(x, y + 34, shown(percent(part, whole)), 28, c["text"], 750),
                    bar(x, y + 46, column - 24, 8, [(percent(part, whole), c["accent"])], c, "r{}".format(i)),
                    text(x, y + 73, "{:,} of {:,} {}".format(part, whole, unit), 12, c["muted"])]
        y += 94
    return picture(y, "Progress of each milestone", out, c)


# ---- README ----

def replace_block(content, name, body):
    pattern = re.compile(r"(<!-- {0}:start[^\n]*-->\n).*?(<!-- {0}:end -->)".format(name), re.S)
    if len(pattern.findall(content)) != 1:
        raise ValueError("needs one pair of {0}:start and {0}:end markers".format(name))
    return pattern.sub(lambda m: m.group(1) + body + m.group(2), content)


def readme_content(content, s, parts, decomp, updated):
    done, total = s["count"]["done"], s["total"]
    badge = "![Progress](https://img.shields.io/badge/Tasks%20done-{}%20%2F%20{}-{}?style=flat-square)".format(
        done, total, "2ea44f" if done == total else "d29922")
    if parts:
        counts = function_counts(parts)
        badge = "![Progress](https://img.shields.io/badge/Functions%20written-{}25-{}?style=flat-square)".format(
            shown(percent(counts[0], sum(counts))), "2ea44f" if counts[0] == sum(counts) else "d29922")
    lines = ["Updated {}, from [`tasks.toml`](docs/progress/tasks.toml):\n\n".format(updated), "| # | Milestone | Goal | Tasks done |\n|---:|---|---|---:|\n"]
    for i, r in enumerate(s["rows"]):
        title = "**{}** (now)".format(r["title"]) if r["state"] == "current" else r["title"]
        lines.append("| {} | {} | {} | {} / {} |\n".format(i + 1, title, r["goal"], r["count"]["done"], r["total"]))
    if parts:
        lines.append("\nA task counts only when all of it is finished. The [list of functions](docs/FUNCTIONS.md) shows more. Of {:,} functions of the original "
                     "game that a port needs,\n**{:,} are written or replaced, {:,} are partly written, {:,} are missing, and {:,} were not checked yet**.\n".format(
                         sum(counts), *counts))
    if decomp:
        lines.append("\nThe port also depends on [Vexx Decompiled](https://github.com/lester0310/Vexx-Decompiled). On {}, {} of its code matched "
                     "the original,\n{} of its functions had a name, and {} of the data was defined in the source.\n".format(
                         decomp["date"], *(shown(percent(*decomp[k])) for k, _, _ in READINESS)))
    content, found = re.subn(r"^!\[Progress\]\(https://img\.shields\.io/[^)]*\)$", lambda m: badge, content, flags=re.M)
    if found != 1:
        raise ValueError("README.md needs one line with the ![Progress] badge")
    return replace_block(content, "progress", "".join(lines))


def site_content(content, s, parts, updated):
    """The website with the figures of today, as text that search engines can read."""
    kinds = [("works", "are written or replaced"), ("partly", "are partly written"), ("missing", "are missing"), ("missing", "were not checked yet")]
    counts = function_counts(parts)
    bars = "".join('<span class="{}" style="flex:{}"></span>'.format(key, n) for (key, _), n in zip(kinds, counts) if n)
    rows = "".join('<li><i class="{}"></i><b>{:,}</b> {}</li>'.format(key, n, label) for (key, label), n in zip(kinds, counts) if n)
    return replace_block(content, "progress", (
        '  <p>The original game has {:,} functions that a port needs:</p>\n  <div class="bar" aria-hidden="true">{}</div>\n  <ul class="counts">{}</ul>\n'
        '  <p class="small">{} of {} planned tasks are completely finished. Updated {}.</p>\n').format(
            sum(counts), bars, rows, s["count"]["done"], s["total"], updated))


# ---- dashboard page ----

def page(s, parts, decomp, history, speed, updated):
    template = (Path(__file__).resolve().parent / "dashboard_template.html").read_text(encoding="utf-8")
    data = {"updated": updated, "states": STATES, "count": s["count"], "total": s["total"],
            "milestones": [{k: r[k] for k in ("id", "title", "goal", "tasks", "count", "total", "state")} for r in s["rows"]],
            "parts": parts, "decomp": decomp, "readiness": READINESS, "history": history, "speed": speed}
    blob = json.dumps(data, ensure_ascii=False).replace("<", "\\u003c")
    if template.count("@@DATA@@") != 1:
        raise ValueError("dashboard_template.html needs one @@DATA@@")
    return template.replace("@@DATA@@", blob)


def build(root, now, decomp_folder=None):
    """Returns {path: content} for everything that is generated. now is like 2026-12-25T15:05-06:00."""
    milestones, lists = load_tasks(root / TASKS), list_functions.read_lists(root)
    add_areas(milestones, lists)
    s = summarize(milestones)
    files = {}
    decomp_path = root / DECOMP
    decomp = json.loads(decomp_path.read_text(encoding="utf-8")) if decomp_path.is_file() else None
    if decomp_folder:
        decomp = read_decomp(decomp_folder)
        files[DECOMP] = json.dumps(decomp) + "\n"
    history = add_to_history(read_history(root / HISTORY), s, now)
    speed = read_history(root / SPEED)
    parts = list_functions.summary(lists)
    updated = max([history[-1]["time"][:10]] + ([decomp["date"]] if decomp else []) + [e["time"][:10] for e in speed])
    files[HISTORY] = "".join(json.dumps(h, ensure_ascii=False) + "\n" for h in history)
    for theme, c in THEMES.items():
        files["{}/phase-{}.svg".format(IMAGES, theme)] = phase_picture(s, parts, updated, c)
        files["{}/milestones-{}.svg".format(IMAGES, theme)] = milestones_picture(s, parts, decomp, c)
    files[README] = readme_content((root / README).read_text(encoding="utf-8"), s, parts, decomp, updated)
    if parts and (root / SITE).is_file():
        files[SITE] = site_content((root / SITE).read_text(encoding="utf-8"), s, parts, updated)
    files[DASHBOARD] = page(s, parts, decomp, history, speed, updated)
    return files, s


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--decomp", metavar="FOLDER", help="folder of Vexx Decompiled, to read its latest figures")
    parser.add_argument("--check", action="store_true", help="change nothing; fail if something is out of date")
    args = parser.parse_args()
    try:
        files, s = build(ROOT, datetime.datetime.now().astimezone().isoformat(timespec="minutes"), args.decomp)
    except (ValueError, OSError) as error:
        sys.exit("ERROR: {}".format(error))
    old = [p for p, content in files.items() if not (ROOT / p).is_file() or (ROOT / p).read_text(encoding="utf-8") != content]
    if args.check:
        if old:
            sys.exit("Out of date: {}\nRun: python3 tools/generate_dashboard.py".format(", ".join(old)))
        print("Everything is up to date.")
        return
    for p in old:
        (ROOT / p).parent.mkdir(parents=True, exist_ok=True)
        (ROOT / p).write_text(files[p], encoding="utf-8")
    print("{} of {} tasks done. Updated {} files.".format(s["count"]["done"], s["total"], len(old)))


if __name__ == "__main__":
    main()
