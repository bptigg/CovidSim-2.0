"""Tests for Tools/dashboard.py, on small made-up run folders. Needs nothing but Python.

    python3 CovidSim/Tests/dashboard_tests.py
"""

import html.parser
import os
import re
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Tools"))

import dashboard  # noqa: E402


def write(folder, name, text):
    with open(os.path.join(folder, name), "w", newline="") as out:
        out.write(text)


def column(values):
    return "".join("%s\n" % value for value in values)


def csv_of(*rows):
    return "".join(",".join(str(cell) for cell in row) + "\n" for row in rows)


class Folders(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = temp.name

    def folder(self, *parts, **files):
        """A run folder of two days of a hundred people, one of whom is the first case."""
        path = os.path.join(self.root, *(parts or ("run",)))
        os.makedirs(path)
        for name, values in (("suceptible", [99] * 1440 + [97] * 1440), ("latent", [0] * 1440 + [2] * 1440),
                             ("infected", [1] * 2880), ("recovered", [0] * 2880), ("hospital", [0] * 2880),
                             ("dead", [0] * 2880)):
            write(path, name + ".CVO", column(values))
        return path


class Reading(Folders):
    def test_minutes_are_put_in_days_at_the_end_of_each_minute(self):
        run = dashboard.load(self.folder())
        self.assertEqual(run.days_run, 2.0)
        self.assertEqual(run.series["susceptible"][0], (1 / 1440, 99))
        self.assertEqual(run.series["susceptible"][-1], (2.0, 97))

    def test_the_daily_files_are_put_on_the_same_time_scale(self):
        path = self.folder()
        # money starts at 1, for the day that has ended; crime, police and prison at 0; approval at the midnight
        write(path, "money.csv", csv_of(["day", "pay", "homes desperate"], [1, 50, 2]))
        write(path, "approval.csv", csv_of(["day", "approval"], [0, 0.5], [1, 0.4]))
        write(path, "crime.csv", csv_of(["day", "offence", "committed", "recorded"], [0, "theft", 3, 1], [0, "arson", 0, 0],
                                        [1, "theft", 2, 2]))
        write(path, "police.csv", csv_of(["day", "open"], [0, 4]))
        write(path, "prison.csv", csv_of(["day", "outsiders inside", "townspeople inside"], [1, 8, 2]))
        run = dashboard.load(path)
        self.assertEqual(run.money["pay"], [(0.5, 50)])
        self.assertEqual(run.approval["approval"], [(0.0, 0.5), (1.0, 0.4)])
        self.assertEqual(run.crime["theft"]["committed"], [(0.5, 3), (1.5, 2)])
        self.assertEqual(run.police["open"], [(0.5, 4)])
        self.assertEqual(run.prison["townspeople inside"], [(1.5, 2)])

    def test_not_recorded_is_no_number(self):
        path = self.folder()
        write(path, "crime.csv", csv_of(["day", "offence", "committed", "recorded"], [0, "theft", 3, "not recorded"]))
        run = dashboard.load(path)
        self.assertEqual(run.crime["theft"]["recorded"], [(0.5, None)])
        self.assertEqual(run.crime["theft"]["committed"], [(0.5, 3)])

    def test_the_new_files_are_read(self):
        path = self.folder()
        write(path, "run.csv", csv_of(["name", "value"], ["town", '"Upper, ""Lower"" town"'], ["seed", 7], ["people", 100]))
        write(path, "infections.csv", csv_of(["minute", "person", "caught in", "place", "x", "y"], [1500, 4, "home", 2, 3, 5]))
        write(path, "events.csv", csv_of(["minute", "what", "from", "to"], [1440, "masks", "off", "on"]))
        write(path, "places.csv", csv_of(["place", "type", "x", "y"], [2, "house", 3, 5]))
        write(path, "crime true.csv", csv_of(["offence", "result", "minute", "x", "y"], ["theft", "done", 5, 1, 2],
                                             ["theft", "no target", 6, 1, 2]))
        run = dashboard.load(path)
        self.assertEqual(run.name, 'Upper, "Lower" town')
        self.assertEqual(run.info["seed"], "7")
        self.assertEqual(run.infections, [dashboard.Infection(1500, 4, "home", 3, 5)])
        self.assertEqual(run.events, [dashboard.Event(1.0, "masks", "off", "on")])
        self.assertEqual(run.places, [("house", 3, 5)])
        self.assertEqual(run.crimes_at, [(1, 2)])

    def test_an_old_folder_without_the_new_files_still_reads(self):
        run = dashboard.load(self.folder("30.12.2026 10.00.00"))
        self.assertEqual(run.name, "30.12.2026 10.00.00")
        self.assertEqual(run.info, {})
        self.assertIsNone(run.infections)
        self.assertIsNone(run.events)
        self.assertIsNone(run.places)
        self.assertEqual((run.money, run.approval, run.crime, run.police, run.prison), ({}, {}, {}, {}, {}))
        self.assertEqual(run.benefits, {})
        self.assertNotIn("level", run.series)

    def test_a_run_stopped_half_way_is_read_as_far_as_it_got(self):
        path = self.folder()
        write(path, "suceptible.CVO", "99\n99\n9")  # cut off in the middle of a line
        write(path, "money.csv", "day,pay,furlough\n1,50,0\n2,4")
        run = dashboard.load(path)
        self.assertEqual(len(run.series["susceptible"]), 2)
        self.assertEqual(run.money["pay"], [(0.5, 50)])

    def test_a_folder_with_no_run_in_it_says_so(self):
        with self.assertRaisesRegex(dashboard.NoRun, "no run"):
            dashboard.find_run(self.root)

    def test_the_latest_run_under_output_is_found(self):
        # day first, so the order of the names is not the order of the runs; "(2)" is a second run in the same second
        self.folder("Output", "30.11.2026 10.00.00")
        self.folder("Output", "02.12.2026 09.00.00")
        latest = self.folder("Output", "02.12.2026 09.00.00 (2)")
        self.assertEqual(dashboard.find_run(self.root), latest)
        self.assertEqual(dashboard.find_run(os.path.join(self.root, "Output")), latest)
        self.assertEqual(dashboard.find_run(latest), latest)


def grown_epidemic(r, first_cases, days, latent=2.5, infectious=10.0):
    """New infections a day where every case passes on r, spread evenly over its infectious time, worked out an hour at
    a time rather than as the dashboard does it."""
    hours = days * 24
    new = [0.0] * hours
    cases = [(0, first_cases, 0)]  # when caught, how many, and hours before they are infectious
    for hour in range(hours):
        middle = hour + 0.5
        for caught, number, waits in cases:
            if caught + waits <= middle < caught + waits + infectious * 24:
                new[hour] += r * number / (infectious * 24)
        if new[hour]:
            cases.append((hour + 0.5, new[hour], latent * 24))
    return [sum(new[day * 24:day * 24 + 24]) for day in range(days)]


class Sums(Folders):
    def test_new_infections_a_day_come_from_infections_csv(self):
        path = self.folder()
        write(path, "infections.csv", csv_of(["minute", "person", "caught in", "place", "x", "y"], [0, 4, "home", 2, 3, 5],
                                             [1439, 5, "out", -1, 3, 5], [1440, 4, "home", 2, 3, 5]))
        self.assertEqual(dashboard.daily_new(dashboard.load(path)), [2, 1])

    def test_without_it_they_are_the_falls_in_suceptible(self):
        path = self.folder()
        write(path, "suceptible.CVO", column([99] * 1439 + [97] + [98] + [95] * 1439))
        self.assertEqual(dashboard.daily_new(dashboard.load(path)), [2, 3])

    def test_r_reads_what_an_epidemic_was_grown_with(self):
        for r, first_cases in ((2.0, 20), (0.7, 1000)):
            new = grown_epidemic(r, first_cases, 60)
            found = dashboard.reproduction(new, first_cases, 2.5, 10.0)
            self.assertEqual(len(found), 60)
            for day in range(20, 45):
                self.assertTrue(1.95 * r / 2 <= found[day] <= 2.05 * r / 2, (r, day, found[day]))

    def test_r_is_left_blank_while_there_is_too_little_to_go_on(self):
        self.assertEqual(dashboard.reproduction([3, 3, 3], 1, 2.5, 10.0), [None, None, None])

    def test_the_disease_times_are_the_run_s_own(self):
        path = self.folder()
        self.assertEqual(dashboard.disease_times(dashboard.load(path)), (2.5, 10.0))
        write(path, "run.csv", csv_of(["name", "value"], ["latent minutes least", 1440], ["latent minutes most", 2880],
                                      ["infectious minutes mean", 7200]))
        self.assertEqual(dashboard.disease_times(dashboard.load(path)), (1.5, 5.0))

    def test_desperate_homes_are_a_share_of_all_homes(self):
        path = self.folder()
        write(path, "money.csv", csv_of(["day", "homes desperate"], [1, 5]))
        self.assertIsNone(dashboard.desperate_share(dashboard.load(path)))
        write(path, "run.csv", csv_of(["name", "value"], ["homes", 40]))
        self.assertEqual(dashboard.desperate_share(dashboard.load(path)), [(0.5, 12.5)])

    def test_the_headline_numbers(self):
        path = self.folder()
        write(path, "infected.CVO", column([1] * 1000 + [7] * 10 + [2] * 1870))
        write(path, "dead.CVO", column([0] * 2000 + [3] * 880))
        write(path, "level.CVO", column([0] * 1440 + [2] * 1440))
        write(path, "infections.csv", csv_of(["minute", "person", "caught in", "place", "x", "y"], [0, 4, "home", 2, 3, 5],
                                             [1440, 4, "home", 2, 3, 5]))
        found = dashboard.headline(dashboard.load(path))
        self.assertEqual((found["infections"], found["people who caught it"], found["most ill at once"], found["deaths"]),
                         (2, 1, 7, 3))
        self.assertEqual((found["days at level 0"], found["days at level 2"]), (1.0, 1.0))


VOID = {"meta", "br", "hr", "input", "img", "link"}


class Page(html.parser.HTMLParser):
    """Checks that every tag is closed in turn, and collects the charts: what is along the bottom of each, the titles
    above them, and the lines in each."""

    def __init__(self, text):
        super().__init__()
        self.open, self.charts, self.wrong = [], [], []
        self.feed(text)
        self.close()

    def handle_starttag(self, tag, attrs):
        if tag not in VOID:
            self.open.append(tag)
        attrs = dict(attrs)
        if tag == "svg":
            self.charts.append({"along": attrs.get("data-along"), "title": attrs.get("aria-label"), "events": 0,
                                "lines": []})
        elif attrs.get("class", "").startswith("event"):
            self.charts[-1]["events"] += tag == "line"
        elif tag == "polyline":
            self.charts[-1]["lines"].append(attrs)

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        self.handle_endtag(tag)

    def handle_endtag(self, tag):
        if tag not in VOID:
            if not self.open or self.open.pop() != tag:
                self.wrong.append(tag)


class Pages(Folders):
    def full_folder(self, name="run", town="Upton", **events):
        path = self.folder(name)
        write(path, "run.csv", csv_of(["name", "value"], ["town", town], ["seed", 7], ["people", 100], ["homes", 40],
                                      ["grid size", 10], ["days", 2]))
        write(path, "infections.csv", csv_of(["minute", "person", "caught in", "place", "x", "y"],
                                             [1500, 4, "home", 2, 3, 5], [1600, 5, "trans", 9, 3, 5]))
        write(path, "events.csv", csv_of(["minute", "what", "from", "to"], [1440, "level", 0, 1], [1440, "masks", "off", "on"]))
        write(path, "places.csv", csv_of(["place", "type", "x", "y"], [2, "house", 3, 5]))
        write(path, "level.CVO", column([0] * 1440 + [1] * 1440))
        write(path, "vaccinated.CVO", column([0] * 2880))
        write(path, "approval.csv", csv_of(["day", "approval", "trust", "cases reported"], [0, 0.5, 0.5, 0],
                                           [1, 0.4, 0.5, 0.01]))
        write(path, "money.csv", csv_of(["day", "average savings", "homes desperate", "pay", "benefit"], [1, 9, 4, 5, 0]))
        write(path, "crime.csv", csv_of(["day", "offence", "committed", "recorded"], [0, "theft", 3, 1], [1, "theft", 2, 2]))
        write(path, "crime true.csv", csv_of(["offence", "result", "x", "y"], ["theft", "done", 1, 2]))
        write(path, "police.csv", csv_of(["day", "open"], [0, 4], [1, 5]))
        write(path, "prison.csv", csv_of(["day", "outsiders inside", "townspeople inside"], [0, 8, 0], [1, 8, 2]))
        return path

    def page(self, *paths):
        text = dashboard.page([dashboard.load(path) for path in paths])
        found = Page(text)
        self.assertEqual((found.wrong, found.open), ([], []))
        return text, found.charts

    def titles(self, charts):
        return [chart["title"] for chart in charts]



class Drawing(Pages):
    def test_the_page_has_every_part_and_loads_nothing(self):
        text, charts = self.page(self.full_folder())
        for heading in ("Upton", "Infections", "R, estimated", "Deaths and hospital", "Where people caught it", "Government",
                        "Approval", "Money", "Crime", "Map"):
            self.assertRegex(text, "<h[12]>%s" % heading)
        for title in ("Caught in the last 7 days", "Desperate homes, %", "theft", "Open police cases", "People in prison",
                      "Lockdown level", "Where it was caught", "Where crimes happened"):
            self.assertIn(title, self.titles(charts))
        for loads in ("http:", "https:", " src=", "<link", "@import", "url("):
            self.assertNotIn(loads, text)
        self.assertIn("timing, not cause", text)
        self.assertIn("reported", text)
        self.assertIn("recorded", text)

    def test_offences_are_named_in_words_and_recorded_crime_can_be_told_apart(self):
        path = self.full_folder()
        write(path, "crime.csv", csv_of(["day", "offence", "committed", "recorded"], [0, "rule_breaking", 3, 1]))
        _, charts = self.page(path)
        chart = next(chart for chart in charts if chart["title"] == "rule breaking")
        self.assertEqual([line["class"] for line in chart["lines"]], ["s1", "s2 dashed"])

    def test_event_lines_are_on_the_charts_over_time_and_no_other(self):
        text, charts = self.page(self.full_folder())
        over_time = [chart for chart in charts if chart["along"] == "days"]
        self.assertGreater(len(over_time), 8)
        for chart in over_time:
            self.assertEqual(chart["events"], 1, chart["title"])  # two at the same time share a line
        for chart in charts:
            if chart["along"] != "days":
                self.assertEqual(chart["events"], 0, chart["title"])
        self.assertIn("level 0 to 1, masks on", text)

    def test_a_town_s_name_is_only_text(self):
        path = self.full_folder(town="<script>alert(1)</script>")
        write(path, "events.csv", csv_of(["minute", "what", "from", "to"], [1440, '"<b onclick=x>"', "off", "on"]))
        text, _ = self.page(path)
        self.assertNotIn("<script>alert", text)
        self.assertNotIn("<b onclick", text)
        self.assertIn("&lt;script&gt;alert(1)", text)

    def test_minute_files_are_thinned_to_hours_without_losing_the_peak(self):
        path = self.full_folder()
        write(path, "infected.CVO", column([1] * 1000 + [97] + [2] * 1879))
        text, charts = self.page(path)
        for chart in charts:
            for line in chart["lines"]:
                self.assertLessEqual(len(line["points"].split()), 2 * 24 + 2, chart["title"])
        self.assertIn("97", text)

    def test_a_part_that_was_off_gets_a_line_and_no_chart(self):
        text, charts = self.page(self.folder("30.12.2026 10.00.00"))
        for said in ("no government", "Approval was not on", "Household budgets were not on", "Crime was not on",
                     "does not record where", "no map"):
            self.assertIn(said, text)
        for title in ("Approval", "Desperate homes, %", "Where it was caught", "Lockdown level"):
            self.assertNotIn(title, self.titles(charts))
        self.assertIn("Infections", text)

    def test_one_very_busy_square_does_not_wash_out_the_rest(self):
        figure = dashboard.map_chart("m", {(0, 0): 100, (1, 0): 25, (2, 0): 1}, 10, [])
        shades = [float(shade) for shade in re.findall(r'fill-opacity="([0-9.]+)"', figure)]
        self.assertEqual(shades[0], 1.0)
        self.assertAlmostEqual(shades[1], 0.62, places=2)  # a quarter as many is half way up the shades
        self.assertIn("square root", figure)

    def test_a_long_run_makes_a_small_page(self):
        path = self.full_folder()
        for name in ("suceptible", "latent", "infected", "recovered", "hospital", "dead", "vaccinated"):
            write(path, name + ".CVO", column(minute % 9973 for minute in range(60 * 1440)))
        write(path, "level.CVO", column(minute // 1440 % 4 for minute in range(60 * 1440)))  # it changes at midnight
        self.assertLess(len(dashboard.page([dashboard.load(path)]).encode()), 2_000_000)

    def test_the_command_writes_one_file(self):
        path = self.full_folder()
        dashboard.main([path])
        with open(os.path.join(path, "dashboard.html"), encoding="utf-8") as file:
            self.assertTrue(file.read().startswith("<!DOCTYPE html>"))
        out = os.path.join(self.root, "elsewhere.html")
        dashboard.main([path, "-o", out])
        self.assertTrue(os.path.isfile(out))


class Benefits(Pages):
    def benefits_folder(self, name="run"):
        path = self.full_folder(name)
        write(path, "benefits.csv", csv_of(
            ["day", "low pay", "homes with low pay", "child", "homes with child", "lost job", "homes with lost job",
             "pension top-up", "homes with pension top-up", "clawed back"],
            [1, 3.5, 4, 1.25, 2, 0, 0, 0.5, 1, 0.1], [2, 4, 5, 1.25, 2, 0, 0, 0.5, 1, 0.1]))
        return path

    def test_benefits_csv_is_read_on_the_same_time_scale_as_money(self):
        run = dashboard.load(self.benefits_folder())
        self.assertEqual(run.benefits["low pay"], [(0.5, 3.5), (1.5, 4)])

    def test_each_benefit_that_was_paid_has_a_chart(self):
        _, charts = self.page(self.benefits_folder())
        titles = self.titles(charts)
        for name in ("low pay", "child", "pension top-up"):
            self.assertIn("All homes' %s benefit, a day" % name, titles)
        self.assertNotIn("All homes' lost job benefit, a day", titles)  # nothing was paid of it

    def test_two_runs_share_a_chart_of_a_benefit(self):
        _, charts = self.page(self.benefits_folder("a"), self.benefits_folder("b"))
        chart = next(chart for chart in charts if chart["title"] == "All homes' low pay benefit, a day")
        self.assertEqual([line["class"] for line in chart["lines"]], ["s1", "s2 dashed"])

    def test_a_change_of_a_benefit_is_an_event_line(self):
        path = self.benefits_folder()
        write(path, "events.csv", csv_of(["minute", "what", "from", "to"],
                                         [1440, "low pay benefit extra a day", 0, 0.022]))
        text, charts = self.page(path)
        self.assertIn("low pay benefit extra a day 0 to 0.022", text)
        self.assertEqual(next(chart for chart in charts if chart["along"] == "days")["events"], 1)


class TwoRuns(Pages):
    def rows(self, text):
        """The headline table, by the name of each number."""
        first = text[text.index("<table"):text.index("</table>")]
        rows = [re.findall(r"<t[dh]>(.*?)</t[dh]>", row) for row in re.findall(r"<tr>(.*?)</tr>", first)]
        return {row[0]: row[1:] for row in rows}

    def test_a_run_beside_itself_differs_in_nothing(self):
        path = self.full_folder()
        text, _ = self.page(path, path)
        rows = self.rows(text)
        self.assertEqual(rows[""], ["first", "second", "second less first"])
        self.assertGreater(len(rows), 5)
        for name, cells in rows.items():
            if name:
                self.assertEqual((cells[0], cells[2]), (cells[1], "0"), name)
        self.assertNotIn("different towns", text)

    def test_the_first_run_is_solid_and_the_second_dashed_on_the_same_axes(self):
        first, second = self.full_folder("a"), self.full_folder("b")
        write(second, "infected.CVO", column([5] * 2880))
        write(second, "events.csv", csv_of(["minute", "what", "from", "to"], [2000, "masks", "off", "on"]))
        text, charts = self.page(first, second)
        ill = next(chart for chart in charts if chart["title"] == "Ill and latent now: ill")
        self.assertEqual([line["class"] for line in ill["lines"]], ["s1", "s2 dashed"])
        for chart in charts:
            if chart["along"] == "days":
                self.assertEqual(chart["events"], 2, chart["title"])  # one of each run's
                self.assertLessEqual(len(chart["lines"]), 2, chart["title"])
        self.assertIn('class="event s1"', text)
        self.assertIn('class="event s2"', text)
        self.assertEqual(self.rows(text)["most ill at once"], ["1", "5", "+4"])
        self.assertIn("Infections by square: second run", self.titles(charts))

    def test_different_towns_are_drawn_with_a_warning(self):
        text, charts = self.page(self.full_folder("a"), self.full_folder("b", town="Downton"))
        self.assertIn("different towns", text)
        self.assertGreater(len(charts), 8)

    def test_a_part_only_one_run_had_is_drawn_for_that_one(self):
        text, charts = self.page(self.full_folder("a"), self.folder("b"))
        self.assertIn("Approval was not on in the second run", text)
        approval = next(chart for chart in charts if chart["title"] == "Approval")
        self.assertEqual([line["class"] for line in approval["lines"]], ["s1"])

    def test_the_command_takes_two_runs(self):
        first, second = self.full_folder("a"), self.full_folder("b")
        out = os.path.join(self.root, "both.html")
        dashboard.main([first, second, "-o", out])
        with open(out, encoding="utf-8") as file:
            self.assertIn("second less first", file.read())


if __name__ == "__main__":
    unittest.main()
