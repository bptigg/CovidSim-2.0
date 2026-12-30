#!/usr/bin/env python3
"""One HTML page of plots from a finished run. Needs Python 3 and nothing else.

    python3 dashboard.py [run-folder]
    python3 dashboard.py first-run-folder second-run-folder     the two on the same axes

The folder is one the simulation wrote under Output/, or anywhere above it, in which case the latest run is taken.
"""

import argparse
import collections
import csv
import datetime
import html
import io
import math
import os
import re

MINUTES_IN_DAY = 1440

# The files with a line a minute, by what the page calls them. The first is spelt as the simulation spells it.
EVERY_MINUTE = {"susceptible": "suceptible", "latent": "latent", "ill": "infected", "recovered": "recovered",
                "hospital": "hospital", "dead": "dead", "level": "level", "equipment": "equipment",
                "vaccinated": "vaccinated"}

Infection = collections.namedtuple("Infection", "minute person kind x y")
Event = collections.namedtuple("Event", "day what before after")


class NoRun(Exception):
    pass


def _is_run(folder):
    return os.path.isfile(os.path.join(folder, "suceptible.CVO"))


def _when(folder):
    """Folders are named for when the run started, day first, with a number for a second one in the same second."""
    found = re.match(r"(\d\d\.\d\d\.\d{4} \d\d\.\d\d\.\d\d)(?: \((\d+)\))?$", os.path.basename(folder))
    if found:
        try:
            started = datetime.datetime.strptime(found.group(1), "%d.%m.%Y %H.%M.%S")
            return (started.timestamp(), int(found.group(2) or 1))
        except ValueError:
            pass
    return (os.path.getmtime(folder), 0)


def find_run(path):
    """The run folder at this path, or the latest under it or under its Output folder."""
    path = os.path.normpath(path)
    if _is_run(path):
        return path
    for above in (os.path.join(path, "Output"), path):
        if os.path.isdir(above):
            runs = [os.path.join(above, name) for name in os.listdir(above)]
            runs = [run for run in runs if _is_run(run)]
            if runs:
                return max(runs, key=_when)
    raise NoRun("There is no run in %s, nor under it." % path)


def _whole_lines(folder, name):
    """The text of a file without any line cut off by a run that was stopped, or None if there is no file."""
    try:
        with open(os.path.join(folder, name), encoding="utf-8", errors="replace", newline="") as file:
            text = file.read()
    except FileNotFoundError:
        return None
    return text[:text.rfind("\n") + 1]


def _table(folder, name):
    """The lines of a CSV file as dictionaries, or None if there is no file."""
    text = _whole_lines(folder, name)
    if text is None:
        return None
    rows = csv.reader(io.StringIO(text, newline=""))
    headings = next(rows, [])
    return [dict(zip(headings, row)) for row in rows if len(row) == len(headings)]


def _number(text):
    """The number a cell holds, or None where it says something else, such as "not recorded"."""
    for kind in (int, float):
        try:
            return kind(text)
        except ValueError:
            pass
    return None


def _columns(rows, offset):
    """Each column of a file with a line a day, as (time in days, value). The offset puts its day numbers on the one
    time scale."""
    found = {}
    for row in rows or []:
        day = _number(row.get("day", ""))
        if day is None:
            continue
        for heading, cell in row.items():
            if heading != "day":
                found.setdefault(heading, []).append((day + offset, _number(cell)))
    return found


class Run:
    """Everything in a run's folder, with all times in days since the run started."""

    def __init__(self, folder):
        self.folder = folder

        self.info = {row["name"]: row["value"] for row in _table(folder, "run.csv") or []}
        self.name = self.info.get("town") or os.path.basename(folder)

        self.series = {}
        for what, file in EVERY_MINUTE.items():
            text = _whole_lines(folder, file + ".CVO")
            if text is not None:
                self.series[what] = [((minute + 1) / MINUTES_IN_DAY, int(line)) for minute, line in enumerate(text.split())]
        self.days_run = len(self.series.get("susceptible", [])) / MINUTES_IN_DAY

        # approval's day is the midnight that starts it; money's is the day that has ended, counted from 1; the others
        # count days from 0, and are put in the middle of theirs
        self.approval = _columns(_table(folder, "approval.csv"), 0.0)
        self.money = _columns(_table(folder, "money.csv"), -0.5)
        self.benefits = _columns(_table(folder, "benefits.csv"), -0.5)  # written only with benefits on
        self.police = _columns(_table(folder, "police.csv"), 0.5)
        self.prison = _columns(_table(folder, "prison.csv"), 0.5)

        offences = {}
        for row in _table(folder, "crime.csv") or []:
            offences.setdefault(row["offence"], []).append(row)
        self.crime = {}
        for offence, rows in offences.items():
            columns = _columns([{key: row[key] for key in row if key != "offence"} for row in rows], 0.5)
            self.crime[offence] = columns

        rows = _table(folder, "infections.csv")
        self.infections = None if rows is None else [
            Infection(int(row["minute"]), int(row["person"]), row["caught in"], int(row["x"]), int(row["y"])) for row in rows]

        rows = _table(folder, "events.csv")
        self.events = None if rows is None else [
            Event(int(row["minute"]) / MINUTES_IN_DAY, row["what"], row["from"], row["to"]) for row in rows]

        rows = _table(folder, "places.csv")
        self.places = None if rows is None else [(row["type"], int(row["x"]), int(row["y"])) for row in rows]

        rows = _table(folder, "crime true.csv")
        self.crimes_at = None if rows is None else [
            (int(row["x"]), int(row["y"])) for row in rows if row.get("result") == "done"]


def load(folder):
    return Run(folder)


def daily_new(run):
    """How many caught it on each day of the run, the last of which may not be a whole one."""
    days = [0] * -(-len(run.series.get("susceptible", [])) // MINUTES_IN_DAY)
    if run.infections is not None:
        for one in run.infections:
            if one.minute // MINUTES_IN_DAY < len(days):
                days[one.minute // MINUTES_IN_DAY] += 1
        return days
    # a folder from before infections.csv: whoever stops being able to catch it has caught it
    before = None
    for minute, (_, now) in enumerate(run.series.get("susceptible", [])):
        if before is not None and now < before:
            days[minute // MINUTES_IN_DAY] += before - now
        before = now
    return days


def disease_times(run):
    """The average latent time and the infectious time, in days: the run's own, or COVID-19's as the simulation has it."""
    def minutes(name, usual):
        return float(run.info.get(name, usual))
    latent = (minutes("latent minutes least", 2880) + minutes("latent minutes most", 4320)) / 2
    return latent / MINUTES_IN_DAY, minutes("infectious minutes mean", 14400) / MINUTES_IN_DAY


def reproduction(new, first_cases, latent, infectious, least=10):
    """An estimate of R for each day: the new cases of the last seven days, over what those days would have seen had
    each case passed on one. A case passes it on evenly from the end of its latent time for its infectious time. The
    first cases start out infectious. None while the divisor is under `least`.

    It is not a count of who infected whom, which the simulation does not record."""
    def share_of_day(day, start):
        """How much of a case's spreading falls on this day, for one that becomes infectious at `start`."""
        return max(0.0, min(day + 1, start + infectious) - max(day, start)) / infectious

    expected = []
    for day in range(len(new)):
        total = first_cases * share_of_day(day, 0.0)
        for caught in range(day + 1):
            total += new[caught] * share_of_day(day, caught + 0.5 + latent)  # caught, on average, at midday
        expected.append(total)

    found = []
    for day in range(len(new)):
        week = slice(max(0, day - 6), day + 1)
        divisor = sum(expected[week])
        found.append(sum(new[week]) / divisor if divisor >= least else None)
    return found


def desperate_share(run):
    """The homes that are desperate, in every hundred, or None where the number of homes is not known."""
    homes = _number(run.info.get("homes", ""))
    if not homes or "homes desperate" not in run.money:
        return None
    return [(day, None if count is None else 100 * count / homes) for day, count in run.money["homes desperate"]]


def headline(run):
    """The numbers at the top of the page, for whatever the folder holds."""
    found = collections.OrderedDict()
    found["infections"] = sum(daily_new(run))
    if run.infections is not None:
        found["people who caught it"] = len({one.person for one in run.infections})
    if run.series.get("ill"):
        found["most ill at once"] = max(value for _, value in run.series["ill"])
    if run.series.get("dead"):
        found["deaths"] = run.series["dead"][-1][1]
    levels = collections.Counter(value for _, value in run.series.get("level", []))
    for level in sorted(levels):
        found["days at level %d" % level] = levels[level] / MINUTES_IN_DAY
    return found

# ---- drawing: every chart is SVG, so it shows where scripts are blocked; the script below only adds tap for a value

WIDTH, LEFT, RIGHT, TOP = 360, 40, 8, 16

# Colours that tell apart for colour-blind readers, chosen again for a dark page.
STYLE = """
:root { --page:#f9f9f9; --card:#fff; --ink:#191919; --soft:#666; --grid:#e7e7e7; --axis:#c2c2c2;
  --s1:#257de0; --s2:#f47230; --s3:#00b894; }
@media (prefers-color-scheme: dark) {
  :root { --page:#0b0b0b; --card:#191919; --ink:#efefef; --soft:#9c9c9c; --grid:#303030; --axis:#474747;
    --s1:#338ced; --s2:#e76624; --s3:#00a888; } }
* { box-sizing:border-box; }
body { margin:0 auto; max-width:1120px; padding:8px; background:var(--page); color:var(--ink);
  font:15px/1.4 system-ui,sans-serif; overflow-wrap:break-word; }
h1 { font-size:22px; margin:8px 0; } h2 { font-size:18px; margin:24px 0 8px; }
.charts { display:grid; grid-template-columns:repeat(auto-fill,minmax(min(320px,100%),1fr)); gap:8px; align-items:start; }
figure { margin:0; padding:8px; background:var(--card); border-radius:6px; min-width:0; }
figcaption { font-weight:600; font-size:14px; }
svg { display:block; width:100%; height:auto; touch-action:pan-y; }
svg text { fill:var(--soft); font-size:11px; }
.grid { stroke:var(--grid); stroke-width:1; } .axis { stroke:var(--axis); stroke-width:1; }
.event { stroke:var(--soft); stroke-width:1; stroke-dasharray:2 3; }
.event.s1 { stroke:var(--s1); } .event.s2 { stroke:var(--s2); }
text.s1 { fill:var(--s1); } svg text.s2 { fill:var(--s2); } svg text.s1 { fill:var(--s1); }
.warning { border-left:4px solid var(--s2); padding-left:8px; }
.one { stroke:var(--soft); stroke-width:1.5; stroke-dasharray:6 4; }
polyline { fill:none; stroke-width:2; stroke-linejoin:round; stroke-linecap:round; }
polyline.s1 { stroke:var(--s1); } polyline.s2 { stroke:var(--s2); } polyline.s3 { stroke:var(--s3); }
.dashed { stroke-dasharray:6 3; }
rect.s1, circle.s1 { fill:var(--s1); } rect.s2, circle.s2 { fill:var(--s2); }
.place { fill:var(--axis); }
.key { font-size:12px; color:var(--soft); margin-right:10px; white-space:nowrap; }
.key i { display:inline-block; width:14px; border-top:3px solid; vertical-align:middle; margin-right:4px; }
.key.s1 i { border-color:var(--s1); } .key.s2 i { border-color:var(--s2); } .key.s3 i { border-color:var(--s3); }
.key.dashed i { border-top-style:dashed; }
.readout { font-size:12px; color:var(--soft); margin:2px 0 0; min-height:1.4em; }
table { border-collapse:collapse; width:100%; background:var(--card); font-size:13px; }
th, td { border-bottom:1px solid var(--grid); padding:3px 2px; text-align:right; font-variant-numeric:tabular-nums; }
th:first-child, td:first-child { text-align:left; }
.words td, .words th { text-align:left; padding-right:8px; }
.note { color:var(--soft); font-size:13px; }
"""

SCRIPT = """
document.querySelectorAll('svg').forEach(function (svg) {
  var out = svg.parentNode.querySelector('.readout');
  function show(event) {
    var mark = event.target.querySelector ? event.target.querySelector('title') : null;
    if (mark && event.target !== svg) { out.textContent = mark.textContent; return; }
    var d = svg.dataset;
    if (d.along !== 'days') return;
    var box = svg.getBoundingClientRect(), x = (event.clientX - box.left) * svg.viewBox.baseVal.width / box.width;
    var day = Math.max(0, Math.min(+d.xmax, (x - d.left) / d.across * d.xmax)), found = {};
    svg.querySelectorAll('polyline').forEach(function (line) {
      var best = null;
      line.getAttribute('points').split(' ').forEach(function (pair) {
        var p = pair.split(','), gap = Math.abs(p[0] - x);
        if (best === null || gap < best[0]) best = [gap, (d.base - p[1]) / d.up * d.ymax];
      });
      var name = line.dataset.name;
      if (best && (!found[name] || best[0] < found[name][0])) found[name] = best;
    });
    out.textContent = 'day ' + day.toFixed(1) + Object.keys(found).map(function (name) {
      return ' | ' + name + ' ' + +found[name][1].toPrecision(3);
    }).join('');
  }
  svg.addEventListener('pointermove', show);
  svg.addEventListener('pointerdown', show);
});
"""


def esc(text):
    """Every name that goes into the page goes through this: town and road names are whatever somebody typed."""
    return html.escape(str(text), quote=True)


def shown(value):
    if value is None:
        return "-"
    if isinstance(value, float) and not value.is_integer():
        return "%.3g" % value if abs(value) < 1000 else "{:,.0f}".format(value)
    return "{:,}".format(int(value))


def ticks(most):
    """Round numbers from nothing to at least the most there is."""
    if most <= 0:
        most = 1
    power = 10 ** math.floor(math.log10(most / 4))
    step = next(power * times for times in (1, 2, 5, 10) if power * times * 4 >= most)
    return [step * i for i in range(int(math.ceil(most / step - 1e-9)) + 1)]


def hourly(points):
    """A file with a line a minute, thinned to the most in each hour."""
    hours = {}
    for day, value in points:
        hour = int(round(day * MINUTES_IN_DAY) - 1) // 60
        if hour not in hours or value > hours[hour][1]:
            hours[hour] = (day, value)
    return [(day, hours[hour][1]) for hour, (day, _) in sorted(hours.items())]


def changes_only(points):
    """A series that goes in steps, cut down to where it changes, and where it ends."""
    kept = [point for i, point in enumerate(points) if i == 0 or point[1] != points[i - 1][1]]
    if points and kept[-1][0] != points[-1][0]:
        kept.append(points[-1])
    return kept


Line = collections.namedtuple("Line", "label points style")


def keys(lines, always=False):
    if len(lines) < 2 and not always:
        return ""
    return "<div>%s</div>" % "".join('<span class="key %s"><i></i>%s</span>' % (line.style, esc(line.label))
                                     for line in lines)


def figure(title, body, key="", note=""):
    return '<figure><figcaption>%s</figcaption>%s%s%s<p class="readout"></p></figure>' % (
        esc(title), key, body, '<div class="note">%s</div>' % esc(note) if note else "")


def line_chart(title, lines, days, events=(), steps=False, note="", at_one=False, keyed=False):
    """A chart over the days of the run. `events` are (day, number, words, style), each drawn as an upright line; the
    style is that of its run where two are drawn."""
    height = 170
    base, up, across = height - 22, height - 22 - TOP, WIDTH - LEFT - RIGHT
    values = [value for line in lines for _, value in line.points if value is not None]
    if not values:
        return figure(title, "", note="Nothing to show: there are no figures for this yet.")
    marks = ticks(max(max(values), 1 if at_one else 0))
    top, days = marks[-1], max(days, 1e-9)

    def x(day):
        return LEFT + across * min(max(day, 0), days) / days

    def y(value):
        return base - up * value / top

    out = ['<svg viewBox="0 0 %d %d" role="img" aria-label="%s" data-along="days" data-xmax="%g" data-ymax="%g" '
           'data-left="%d" data-across="%d" data-base="%d" data-up="%d">'
           % (WIDTH, height, esc(title), days, top, LEFT, across, base, up)]
    for mark in marks:
        out.append('<line class="%s" x1="%d" x2="%d" y1="%.1f" y2="%.1f"/><text x="%d" y="%.1f" text-anchor="end">%s</text>'
                   % ("grid" if mark else "axis", LEFT, WIDTH - RIGHT, y(mark), y(mark), LEFT - 4, y(mark) + 4,
                      "%gk" % (mark / 1000) if top >= 10000 and mark else "%g" % mark))
    every = max(1, int(round(ticks(days)[1])))
    for day in range(0, int(days) + 1, every):
        out.append('<text x="%.1f" y="%d" text-anchor="middle">%d</text>' % (x(day), base + 13, day))
    out.append('<text x="2" y="%d">day</text>' % (base + 13))
    numbered = -100.0
    for day, number, words, style in events:
        at = x(day) + (1.5 if style == "s2" else 0)  # so that one run's line does not hide the other's
        out.append('<line class="%s" x1="%.1f" x2="%.1f" y1="%d" y2="%d"><title>%s</title></line>'
                   % (" ".join(["event", style]).strip(), at, at, TOP, base, esc(words)))
        if x(day) - numbered >= 12:  # no room for a number on every one of lines close together
            numbered = x(day)
            out.append('<text class="%s" x="%.1f" y="11" text-anchor="middle">%d</text>'
                       % (" ".join(["event-number", style]).strip(), at, number))
    if at_one:
        out.append('<line class="one" x1="%d" x2="%d" y1="%.1f" y2="%.1f"/>' % (LEFT, WIDTH - RIGHT, y(1), y(1)))
    for line in lines:
        piece = []
        for day, value in list(line.points) + [(None, None)]:
            if value is not None:
                if steps and piece:
                    piece.append((x(day), piece[-1][1]))
                piece.append((x(day), y(value)))
            elif piece:
                if len(piece) == 1:
                    piece.append((piece[0][0] + 1, piece[0][1]))
                out.append('<polyline class="%s" data-name="%s" points="%s"/>' % (
                    line.style, esc(line.label), " ".join("%.1f,%.1f" % point for point in piece)))
                piece = []
    out.append("</svg>")
    return figure(title, "".join(out), keys(lines, keyed), note)


Bars = collections.namedtuple("Bars", "label values style")


def bar_chart(title, names, groups, keyed=False):
    """A bar across for each name, one for each group."""
    thick, gap, left = 12, 8, 70
    height = len(names) * (thick * len(groups) + gap) + gap
    most = max([value for group in groups for value in group.values] + [1])
    out = ['<svg viewBox="0 0 %d %d" role="img" aria-label="%s" data-along="kinds">' % (WIDTH, height, esc(title))]
    y = gap
    for i, name in enumerate(names):
        out.append('<text x="%d" y="%.1f" text-anchor="end">%s</text>' % (left - 4, y + thick * len(groups) / 2 + 4, esc(name)))
        for group in groups:
            long = (WIDTH - left - 40) * group.values[i] / most
            said = "%s, %s: %s" % (name, group.label, shown(group.values[i]))
            out.append('<rect class="%s" x="%d" y="%d" width="%.1f" height="%d"><title>%s</title></rect>'
                       '<text x="%.1f" y="%d">%s</text>' % (group.style, left, y, long, thick - 2, esc(said),
                                                            left + long + 4, y + thick - 3, shown(group.values[i])))
            y += thick
        y += gap
    out.append('<line class="axis" x1="%d" x2="%d" y1="0" y2="%d"/></svg>' % (left, left, height))
    return figure(title, "".join(out), keys(groups, keyed))


def map_chart(title, counts, size, places, style="s1", most=None):
    """The town's grid, each square shaded by how much happened on it, with a dot for each building. Square 0 0 is at the
    top left, as cvsn draws it."""
    side = WIDTH - 2
    cell = side / size
    most = max(counts.values(), default=0) if most is None else most
    there = collections.defaultdict(list)
    for kind, x, y in places or []:
        there[(x, y)].append(kind)
    out = ['<svg viewBox="0 0 %d %d" role="img" aria-label="%s" data-along="squares">' % (WIDTH, WIDTH, esc(title)),
           '<rect class="axis" x="1" y="1" width="%d" height="%d" fill="none"/>' % (side, side)]
    for x, y in there:
        out.append('<circle class="place" cx="%.1f" cy="%.1f" r="%.1f"/>'
                   % (1 + (x + 0.5) * cell, 1 + (y + 0.5) * cell, max(1.0, cell * 0.18)))
    for (x, y), count in sorted(counts.items()):
        said = "square %d %d: %d" % (x, y, count)
        if (x, y) in there:
            said += " (%s)" % ", ".join(sorted(set(there[(x, y)])))
        out.append('<rect class="%s" x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill-opacity="%.2f"><title>%s</title></rect>'
                   % (style, 1 + x * cell, 1 + y * cell, cell, cell, 0.25 + 0.75 * math.sqrt(count / most), esc(said)))
    out.append("</svg>")
    return figure(title, "".join(out), note="Darker is more, by the square root so that one busy square does not hide the rest; the most on one "
                       "square is %d. Dots are buildings." % most)


# ---- the page, top to bottom

KINDS = [("home", "home"), ("school", "school"), ("work", "work"), ("hosp", "hospital"), ("venue", "venue"),
         ("trans", "transport"), ("car", "car"), ("out", "outdoors")]
PARTS = ["trust", "worry", "patience", "money", "fairness"]
PAY = ["pay", "furlough", "sick pay", "benefit", "pension"]
BENEFITS = ["low pay", "child", "lost job", "pension top-up"]  # which add up to "benefit"


def said_of(event):
    if event.after in ("on", "off"):
        return "%s %s" % (event.what, event.after)
    return "%s %s to %s" % (event.what, event.before, event.after)


def events_of(run):
    """What the government changed, as (day, number, words), with everything done at one time together. A folder from
    before events.csv still has the level."""
    events = run.events
    if events is None:
        level = changes_only(run.series.get("level", []))
        events = [Event(day, "level", "%d" % level[i - 1][1], "%d" % value)
                  for i, (day, value) in enumerate(level) if i and value != level[i - 1][1]]
    together = collections.OrderedDict()
    for event in events:
        together.setdefault(event.day, []).append(said_of(event))
    return [(day, number, ", ".join(words)) for number, (day, words) in enumerate(together.items(), 1)]


def note(text):
    return '<p class="note">%s</p>' % esc(text)


def section(title, *parts):
    return "<h2>%s</h2>%s" % (esc(title), "".join(parts))


def charts(*figures):
    return '<div class="charts">%s</div>' % "".join(figures)


def table(headings, rows, kind="figures"):
    return '<table class="%s"><tr>%s</tr>%s</table>' % (
        kind, "".join("<th>%s</th>" % esc(heading) for heading in headings),
        "".join("<tr>%s</tr>" % "".join("<td>%s</td>" % esc(cell) for cell in row) for row in rows))


def which_run(run):
    said = ["seed %s" % run.info["seed"]] if "seed" in run.info else []
    if "people" in run.info:
        said.append("%s people" % run.info["people"])
    said.append("%s days run" % shown(round(run.days_run, 1)))
    said.append("folder %s" % os.path.basename(run.folder))
    changed = ["%s = %s" % (name[len("setting "):], value) for name, value in run.info.items() if name.startswith("setting ")]
    out = note(", ".join(said))
    if changed:
        out += '<details class="note"><summary>Settings not at their usual value</summary>%s</details>' % "<br>".join(
            map(esc, changed))
    return out


# A chart over time, before it is known whether it is for one run or two
Chart = collections.namedtuple("Chart", "title lines options")


def chart(title, *lines, **options):
    return Chart(title, list(lines), options)


def over_time(run):
    """The charts over the days of one run, by section. A section that was off has a sentence instead, with {} where
    the run is to be named."""
    days = run.days_run
    new = daily_new(run)
    found = collections.OrderedDict()

    def every_hour(title, *what):
        return chart(title, *[Line(label, hourly(run.series.get(name, [])), "s%d" % i)
                              for i, (label, name) in enumerate(what, 1)])

    true_week = [(day, sum(new[max(0, day - 7):day])) for day in range(int(days) + 1)]
    week = [Line("caught, truly", true_week, "s1")]
    people = _number(run.info.get("people", ""))
    if "cases reported" in run.approval and people:
        week.append(Line("reported to the government",
                         [(day, None if share is None else share * people) for day, share in run.approval["cases reported"]], "s2"))
    found["Infections"] = [
        every_hour("Ill and latent now", ("ill", "ill"), ("latent", "latent")),
        chart("New each day", Line("new", [(day + 0.5, count) for day, count in enumerate(new)], "s1")),
        chart("Caught in the last 7 days", *week)]

    r = reproduction(new[:int(days)], 1, *disease_times(run))
    found["R, estimated"] = [chart("R, estimated", Line("R", [(day + 0.5, value) for day, value in enumerate(r)], "s1"),
                                   at_one=True)]

    found["Deaths and hospital"] = [every_hour("In hospital", ("in hospital", "hospital")),
                                    every_hour("Deaths so far", ("deaths", "dead"))]

    if "level" not in run.series:
        found["Government"] = "There was no government in {}, so nothing was ordered."
    else:
        found["Government"] = [chart("Lockdown level", Line("level", changes_only(run.series["level"]), "s1"), steps=True)]
        doses = run.series.get("vaccinated", [])
        if doses and doses[-1][1] > 0:
            found["Government"].append(chart("Doses of vaccine given", Line("doses", hourly(doses), "s1")))

    if not run.approval:
        found["Approval"] = "Approval was not on in {}."
    else:
        found["Approval"] = [chart(title, Line(column, run.approval[column], "s1"))
                             for title, column in [("Approval", "approval"), ("Fear", "fear")]
                             + [("Approval: " + part, part) for part in PARTS] if column in run.approval]

    if not run.money:
        found["Money"] = "Household budgets were not on in {}."
    else:
        money = []
        share = desperate_share(run)
        if share is not None:
            money.append(chart("Desperate homes, %", Line("desperate, %", share, "s1"),
                               note="Of the homes there were at the start."))
        else:
            money.append(chart("Desperate homes", Line("desperate", run.money.get("homes desperate", []), "s1")))
        money.append(chart("Average savings of a home", Line("savings", run.money.get("average savings", []), "s1")))
        for column in PAY:
            if any(value for _, value in run.money.get(column, [])):
                money.append(chart("All homes' %s, a day" % column, Line(column, run.money[column], "s1")))
        for column in BENEFITS:
            if any(value for _, value in run.benefits.get(column, [])):
                money.append(chart("All homes' %s benefit, a day" % column, Line(column, run.benefits[column], "s1")))
        found["Money"] = money

    if not run.crime:
        found["Crime"] = "Crime was not on in {}."
    else:
        crime = []
        for offence, columns in run.crime.items():
            if any(value for _, value in columns.get("committed", [])):
                lines = [Line("committed", columns["committed"], "s1")]
                if any(value is not None for _, value in columns.get("recorded", [])):
                    lines.append(Line("recorded by police", columns["recorded"], "s2 dashed"))
                crime.append(chart(offence.replace("_", " "), *lines))
        if "open" in run.police:
            crime.append(chart("Open police cases", Line("open", run.police["open"], "s1")))
        inside = [Line(label, run.prison[column], style) for label, column, style in
                  (("townspeople", "townspeople inside", "s1"), ("outsiders", "outsiders inside", "s2")) if column in run.prison]
        if inside:
            crime.append(chart("People in prison", *inside))
        found["Crime"] = crime
    return found


RUNS = ["first", "second"]
RUN_STYLES = ["s1", "s2 dashed"]


def side_by_side(sections):
    """The charts of two runs as one set, a chart for each thing measured, with a line for each run that has it."""
    found = collections.OrderedDict()
    for k, charts_of_run in enumerate(sections):
        for one in charts_of_run:
            for line in one.lines:
                title = one.title if len(one.lines) == 1 else "%s: %s" % (one.title, line.label)
                # a chart that has one line in one run and two in the other is still one chart for each line
                together = found.setdefault((one.title, line.label), Chart(title, [], dict(one.options, keyed=True)))
                together.lines.append(Line(RUNS[k], line.points, RUN_STYLES[k]))
    labels = collections.Counter(title for title, _ in found)
    return [Chart("%s: %s" % (title, label) if labels[title] > 1 else title, both.lines, both.options)
            for (title, label), both in found.items()]


def different_towns(runs):
    return any(runs[0].info.get(name) and runs[1].info.get(name) and runs[0].info[name] != runs[1].info[name]
               for name in ("town", "people", "grid size"))


def headline_table(runs):
    found = [headline(run) for run in runs]
    if len(runs) == 1:
        return table(["", "This run"], [[name, shown(value)] for name, value in found[0].items()])
    rows = []
    for name in list(found[0]) + [name for name in found[1] if name not in found[0]]:
        # a level that one run never reached is no days there, if that run had a government at all
        first, second = [numbers.get(name, 0 if name.startswith("days at") and "level" in run.series else None)
                         for numbers, run in zip(found, runs)]
        less = "-"
        if first is not None and second is not None:
            less = ("+" if second > first else "-" if second < first else "") + shown(abs(second - first))
        rows.append([name, shown(first), shown(second), less])
    return table(["", "first", "second", "second less first"], rows)


def where_caught(runs):
    who = ["this run"] if len(runs) == 1 else ["the %s run" % name for name in RUNS]
    missing = [note("%s does not record where people caught it: it is from before infections.csv."
                    % ("This folder" if len(runs) == 1 else "The folder of " + who[k]))
               for k, run in enumerate(runs) if run.infections is None]
    groups, tables = [], []
    for k, run in enumerate(runs):
        if run.infections is None:
            continue
        counts = collections.Counter(one.kind for one in run.infections)
        groups.append(Bars("caught" if len(runs) == 1 else RUNS[k], [counts[kind] for kind, _ in KINDS], "s%d" % (k + 1)))
        weeks = collections.defaultdict(collections.Counter)
        for one in run.infections:
            weeks[one.minute // (7 * MINUTES_IN_DAY)][one.kind] += 1
        if len(runs) > 1:
            tables.append(note("By week, %s:" % who[k]))
        tables.append(table(["week"] + [kind for kind, _ in KINDS],
                            [[number + 1] + [weeks[number][kind] for kind, _ in KINDS]
                             for number in range(max(weeks, default=-1) + 1)]))
    if not groups:
        return missing
    bars = bar_chart("Where it was caught", [name for _, name in KINDS], groups, keyed=len(runs) > 1)
    return [charts(bars)] + tables + missing


def the_maps(runs):
    found, missing = [], []
    with_places = [run for run in runs if run.infections is not None]
    if not with_places:
        return [note("There is no map: this folder does not record where anything was caught.")]
    caught = [collections.Counter((one.x, one.y) for one in run.infections or []) for run in runs]
    crimes = [collections.Counter(run.crimes_at or []) for run in runs]
    for k, run in enumerate(runs):
        label = "" if len(runs) == 1 else ": %s run" % RUNS[k]
        if run.infections is None:
            missing.append(note("There is no map of the %s run: its folder does not record where anything was caught." % RUNS[k]))
            continue
        size = int(run.info.get("grid size", 0)) or 1 + max(
            [max(x, y) for _, x, y in run.places or []] + [max(one.x, one.y) for one in run.infections] + [0])
        # both runs to one scale of darkness
        found.append(map_chart("Infections by square" + label, caught[k], size, run.places,
                               most=max(max(counts.values(), default=0) for counts in caught)))
        if run.crimes_at is not None:
            found.append(map_chart("Where crimes happened" + label, crimes[k], size, run.places, "s2",
                                   most=max(max(counts.values(), default=0) for counts in crimes)))
    return [charts(*found)] + missing


def page(runs):
    """The whole page, for one run or for two."""
    two = len(runs) > 1
    who = ["this run"] if not two else ["the %s run" % name for name in RUNS]
    days = max(run.days_run for run in runs)
    events = [events_of(run) for run in runs]
    marks = [(day, number, words if not two else "%s run: %s" % (RUNS[k], words), "s%d" % (k + 1) if two else "")
             for k, found in enumerate(events) for day, number, words in found]
    sections = [over_time(run) for run in runs]

    def draw(title):
        """A section of charts over time, and whatever has to be said of a run that had no part of it."""
        had = [found[title] if isinstance(found[title], list) else [] for found in sections]
        said = [note(found[title].format(who[k])) for k, found in enumerate(sections) if not isinstance(found[title], list)]
        if not any(had):
            return said
        drawn = side_by_side(had) if two else had[0]
        return [charts(*[line_chart(one.title, one.lines, days, marks, **one.options) for one in drawn])] + said

    title = " and ".join(collections.OrderedDict.fromkeys(run.name for run in runs))
    body = ["<h1>%s</h1>" % esc(title)]
    for k, run in enumerate(runs):
        if two:
            body.append('<p><span class="key %s"><i></i><b>%s run</b>: %s</span></p>' % (RUN_STYLES[k], RUNS[k], esc(run.name)))
        body.append(which_run(run))
    if two and different_towns(runs):
        body.append('<p class="warning">These are different towns, so a difference between them may be the town\'s.</p>')
    body.append(headline_table(runs))

    body.append(section("Infections", *draw("Infections")))

    latent, infectious = disease_times(runs[0])
    body.append(section("R, estimated", *draw("R, estimated") + [
        note("An estimate from the daily counts, taking each case to spread evenly for %g days from %g days after "
             "catching it%s. It is blank while there are too few cases to go on. Isolation, masks and vaccines "
             "change when and how much people spread, and this takes no account of that."
             % (infectious, latent, "" if runs[0].info else " (assumed: this folder does not say)"))]))

    body.append(section("Deaths and hospital", *draw("Deaths and hospital")))
    body.append(section("Where people caught it", *where_caught(runs)))

    government = draw("Government")
    governed = [k for k, run in enumerate(runs) if "level" in run.series]
    if governed:
        rows = [([RUNS[k]] if two else []) + [number, "day %g: %s" % (round(day, 2), words)]
                for k in governed for day, number, words in events[k]]
        government.append(table((["run"] if two else []) + ["line", "day: what changed"], rows, "words") if rows
                          else note("The government ordered nothing."))
        government += [note("Which measures were ordered is not recorded in %s; only the level is."
                            % ("this folder" if not two else "the folder of " + who[k]))
                       for k in governed if runs[k].events is None]
        government.append(note("The numbered upright lines on the charts over time mark when orders changed. A line marks "
                               "timing, not cause."))
    body.append(section("Government", *government))

    body.append(section("Approval", *draw("Approval")))
    body.append(section("Money", *draw("Money")))
    crime = draw("Crime")
    if any(run.crime for run in runs):
        crime.insert(0, note("Each a day. What was committed is the truth; recorded is what the police wrote down."))
    body.append(section("Crime", *crime))
    body.append(section("Map", *the_maps(runs)))

    body.append(note("This is one run, one roll of the dice. The same town with another seed may go quite differently."
                     + (" Two runs that differ prove nothing by themselves." if two else "")))
    return ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">'
            '<meta name="viewport" content="width=device-width, initial-scale=1"><title>%s</title><style>%s</style></head>'
            "<body>%s<script>%s</script></body></html>" % (esc(title), STYLE, "".join(body), SCRIPT))


def main(arguments=None):
    parser = argparse.ArgumentParser(description="Draw a finished run as one HTML page.")
    parser.add_argument("run", nargs="?", default=".", help="the run's folder, or one above it for the latest run")
    parser.add_argument("second", nargs="?", help="another run, to draw beside the first")
    parser.add_argument("-o", "--out", help="where to write the page; by default dashboard.html in the first run's folder")
    asked = parser.parse_args(arguments)
    try:
        folders = [find_run(path) for path in (asked.run, asked.second) if path is not None]
    except NoRun as problem:
        parser.error(str(problem))
    out = asked.out or os.path.join(folders[0], "dashboard.html")
    with open(out, "w", encoding="utf-8") as file:
        file.write(page([load(folder) for folder in folders]))
    print("Wrote " + out)


if __name__ == "__main__":
    main()
