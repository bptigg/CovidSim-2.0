#!/usr/bin/env python3
"""Writes the commands that build a small English town, for "cvsn edit".

    python3 make_town.py --people 10000 > base-town.txt

The same arguments give the same bytes on every machine: every sum is in whole numbers, nothing is drawn at random, and
every line ends in a single newline. See "The base town" in CovidSim/MODEL.md for what is measured and what is guessed.
"""
import argparse
import sys

# The town of 10,000 that everything is scaled from.
PEOPLE = 10000
JOBS = 4640  # 57.1% of over-16s in towns of 5,000 to 20,000 work (ONS, Census 2021), and nobody commutes

# Homes of 1 to 6 people, in 100 (Census 2021, England and Wales)
HOME_SIZES = [30, 34, 16, 13, 4, 3]

# type, how many in a town of 10,000, staff in each, capacity of each, the rest, how it is laid out
CENTRE, ABOUT = "centre", "about"
PLACES = [
    ("police", 1, 10, 6, "", CENTRE),  # officers: police workforce, England and Wales, 2026; cells a guess
    ("supermarket", 2, 100, 400, "hours=07:00-22:00", CENTRE),  # numbers and staff a guess
    ("shop", 45, 8, 40, "hours=09:00-18:00", CENTRE),  # guess; some are put in clusters among the homes
    ("pub", 5, 12, 80, "hours=11:00-23:00", CENTRE),  # 5.4 per 10,000 (whito.co.uk); staff a guess
    ("cafe", 6, 8, 40, "hours=08:00-17:00", CENTRE),  # 5.4 per 10,000; staff a guess
    ("restaurant", 9, 12, 60, "hours=12:00-23:00", CENTRE),  # 5.6 per 10,000, and more for takeaways
    ("cinema", 1, 20, 200, "hours=12:00-23:00", CENTRE),  # guess
    ("hospital", 1, 120, 150, "beds=24", ABOUT),  # 2.4 beds per 1,000 (BMA, UK); staff a guess
    ("place-of-worship", 6, 4, 150, "hours=09:00-20:00", ABOUT),  # guess; 2 would both have the same days off
    ("primary-school", 3, 35, 300, "hours=09:00-15:00", ABOUT),  # average 272 pupils (DfE); staff a guess
    ("secondary-school", 1, 80, 720, "hours=08:30-15:30", ABOUT),  # sized for the pupils the town has; staff a guess
    ("college", 1, 40, 320, "hours=09:00-16:30", ABOUT),  # a sixth form; guess
    ("nursery", 8, 15, 110, "hours=08:00-18:00", ABOUT),  # 95 children and 15 staff; guess
    ("park", 4, 0, 2000, "", ABOUT),  # open places: guess
    ("playground", 5, 0, 50, "", ABOUT),
    ("sports-ground", 2, 0, 300, "", ABOUT),
    ("nature-reserve", 1, 0, 5000, "", ABOUT),
]
SCHOOLS = ["nursery", "primary-school", "secondary-school", "college"]  # never fewer than the children need

# Offices, factories, surgeries and care homes take the jobs that are left, in these sizes, over and over. A guess.
WORK_SIZES = [4, 4, 4, 4, 8, 8, 8, 15, 15, 30, 60, 120]
BIG_WORK = 30  # this many staff or more, and it is put on the west side of the town

PRISON = [("prison.places", 40), ("prison.outsiders", 14), ("prison.staff", 15)]  # about 139 in 100,000 are inside

SETTINGS = [
    ("homes.families", "on"),
    ("work.share", "0.77"),  # about 75% of 16 to 64s work (GOV.UK, 2026), and jobs are a little short of those who would
    ("work.share_over_65", "0.12"),  # ONS, 2022
    ("money.pension", "1.1"),  # a guess
    # Household money, which is counted only when a study turns money.budgets on. Lower than the usual values, so that one
    # wage can pay a home's way; chosen by the project's owner, and guesses all the same
    ("money.rent", "0.3"),
    ("money.needs_adult", "0.12"),
    ("money.needs_child", "0.06"),
    ("money.wants_adult", "0.15"),
    # Benefits at British rates, so that the town is solvent when budgets are on. They too count only then
    ("benefits.on", "on"),
    ("cars.owned", "0.78"),  # England
    ("meet_ups", "0.3"),
    ("travel.leave_in_time", "on"),
    ("travel.leave_early_for_work", "on"),
    ("travel.walk_with_purpose", "on"),
    ("travel.real_speeds", "on"),
]

CLUSTERS = [(1, 1, 4), (3, 1, 4), (2, 3, 4)]  # where the shops among the homes are, in quarters of the town
CLUSTER_SHOPS = 4
CAR_PARKS, CAR_PARK_SPACES = 4, 100  # in the centre; a guess
BUS_STOPS = [(15, 15), (50, 15), (85, 15), (85, 50), (85, 85), (50, 85), (15, 85), (15, 50)]  # hundredths of the town


def scaled(number, people):
    """How many of something there are in a town of so many, when there are this many in one of 10,000."""
    return max(1, (number * people + PEOPLE // 2) // PEOPLE)


def home_sizes(people):
    """A list of how many each home holds, which add up to the people, with the sizes spread evenly along it."""
    mean_hundredths = sum(size * share for size, share in enumerate(HOME_SIZES, 1))
    homes = (people * 100 + mean_hundredths // 2) // mean_hundredths
    counts = [(homes * share + 50) // 100 for share in HOME_SIZES]
    counts[0] = people - sum(size * count for size, count in enumerate(counts[1:], 2))  # those who live alone take up the slack
    return interleave([[size] * count for size, count in enumerate(counts, 1)])


def interleave(lists):
    """All that is in the lists, each list spread evenly along the result."""
    keyed = []
    for which, items in enumerate(lists):
        keyed += [((2 * i + 1) * 1000000 // (2 * len(items)), which, i, item) for i, item in enumerate(items)]
    return [item for _, _, _, item in sorted(keyed, key=lambda one: one[:3])]


def places_of(people):
    """Every place with a building of its own, as (type, staff, capacity, rest, where)."""
    made = []
    for kind, number, staff, capacity, rest, where in PLACES:
        if kind in SCHOOLS:
            many = max(1, (number * people + PEOPLE - 1) // PEOPLE)
        else:
            many = scaled(number, people)
        share = number * people
        if share < PEOPLE:  # less than one of it belongs to a town this small, so the one it has is smaller
            staff = staff and max(1, staff * share // PEOPLE)
            capacity = max(staff + 1, capacity * share // PEOPLE)
            if rest == "beds=24":
                rest = "beds=%d" % max(1, 24 * share // PEOPLE)
        made += [(kind, staff, capacity, rest, where)] * many
    return made


def work_places(jobs):
    """How many staff each ordinary workplace has, to take up this many jobs."""
    sizes = []
    while jobs > 0:
        size = min(WORK_SIZES[len(sizes) % len(WORK_SIZES)], jobs)
        sizes.append(size)
        jobs -= size
    return sizes


def build(people, per_square, spacing):
    homes = home_sizes(people)
    places = places_of(people)
    stops = len(BUS_STOPS)
    station_staff = 2 * stops + 4
    work = work_places(people * JOBS // PEOPLE - sum(place[1] for place in places) - station_staff)
    car_parks = scaled(CAR_PARKS, people)
    home_squares = (len(homes) + per_square - 1) // per_square

    # the smallest town with a square for everything. Buildings stand on squares with a road through them as well as between
    # the roads, as a real square of 80 metres with a street in it has homes along it
    wanted = len(places) + len(work) + stops + 1 + car_parks + home_squares
    size = spacing + 1
    while size ** 2 < wanted:
        size += 1
    free = [(x, y) for x in range(size) for y in range(size)]
    middle = size - 1  # twice the middle of the town, so that the sums stay whole

    def from_middle(square):
        across, up = abs(2 * square[0] - middle), abs(2 * square[1] - middle)
        return (across * across + up * up, square)

    free.sort(key=from_middle)
    left = list(free)

    def nearest(x, y):
        """Takes the free square nearest this one, which is given in thousandths of the town."""
        square = min(left, key=lambda s: ((1000 * s[0] - x * (size - 1)) ** 2 + (1000 * s[1] - y * (size - 1)) ** 2, s))
        left.remove(square)
        return square

    built = []  # (square, type, staff, capacity, rest)

    # stations first, as their places are fixed
    stations = [nearest(x * 10, y * 10) for x, y in BUS_STOPS]
    train = nearest(500, 500)

    # shops among the homes
    shops = [place for place in places if place[0] == "shop"]
    central = [place for place in places if place[4] == CENTRE and place[0] != "shop"]
    clusters = min(len(CLUSTERS), len(shops) // (2 * CLUSTER_SHOPS))
    for across, up, quarters in CLUSTERS[:clusters]:
        for place in shops[:CLUSTER_SHOPS]:
            built.append((nearest(across * 1000 // quarters, up * 1000 // quarters), place))
        shops = shops[CLUSTER_SHOPS:]

    # the centre: shops, pubs, police and the rest, taking turns, with the car parks among them
    order = interleave([central, shops])
    parks_at = []
    every = max(1, len(order) // car_parks)
    for i, place in enumerate(order):
        if i % every == every // 2 and len(parks_at) < car_parks:
            parks_at.append(left.pop(0))
        built.append((left.pop(0), place))
    while len(parks_at) < car_parks:
        parks_at.append(left.pop(0))

    # schools, parks and the like spread about: the points of an even scatter, each to the nearest free square
    scattered = 0

    def scatter():
        nonlocal scattered
        scattered += 1
        return nearest(scattered * 754877666 % 1000000000 // 1000000, scattered * 569840296 % 1000000000 // 1000000)

    for place in places:
        if place[4] == ABOUT:
            built.append((scatter(), place))

    # most big workplaces on the west side, and the small ones spread about
    west = sorted(left, key=lambda s: (s[0], abs(2 * s[1] - middle), s[1]))
    for staff in [staff for staff in work if staff >= BIG_WORK]:
        square = west.pop(0)
        left.remove(square)
        built.append((square, ("work", staff, staff, "", ABOUT)))
    for staff in [staff for staff in work if staff < BIG_WORK]:
        built.append((scatter(), ("work", staff, staff, "", ABOUT)))

    # homes on what is left, from the middle outwards, four in five with a garden
    lived_on = []
    next_home = 0
    for square in left[:home_squares]:
        with_garden, without = [], []
        for holds in homes[next_home:next_home + per_square]:
            (with_garden if next_home % 5 else without).append(holds)
            next_home += 1
        lived_on.append((square, with_garden, without))
    assert next_home == len(homes)

    command = "python3 make_town.py --people %d" % people
    if per_square != HOMES_PER_SQUARE:
        command += " --homes-per-square %d" % per_square
    if spacing != ROAD_SPACING:
        command += " --road-spacing %d" % spacing
    out = [
        "# Made by: %s > base-town.txt" % command,
        "# Do not edit this file by hand: change make_town.py and run it again.",
        "# Build the town with:  cvsn edit base-town.cvsn < Scenarios/base-town.txt",
        "# %d people, %d homes, %d workplaces besides shops, schools and the like, %d jobs in all." % (
            people, len(homes), len(work), people * JOBS // PEOPLE),
        'set name "Base town"',
        "set grid_size %d" % size,
        "set people %d" % people,
        "set days 60",
    ]
    out += ["set %s %s" % setting for setting in SETTINGS]
    out += ["set %s %d" % (name, scaled(number, people)) for name, number in PRISON]
    for square, (kind, staff, capacity, rest, _) in built:
        line = "place %s %d %d staff=%d capacity=%d" % ((kind,) + square + (staff, capacity))
        out.append(line + (" " + rest if rest else ""))
    for square, with_garden, without in lived_on:
        for holds, garden in ((with_garden, " garden"), (without, "")):
            if holds:
                out.append("homes %d %d %s%s" % (square + (",".join(str(n) for n in holds), garden)))
    for square in stations:
        out.append("station %d %d bus staff=2" % square)
    out.append("station %d %d bus,train staff=4" % train)
    for name, calls, loop in (("Circular", stations, " loop"), ("Cross", [stations[0], train, stations[4]], ""),
                              ("Cross 2", [stations[2], train, stations[6]], "")):
        out.append('line "%s" bus%s' % (name, loop))
        out += ['stop "%s" %d %d' % ((name,) + square) for square in calls]
    for a in range(0, size, spacing):
        kind = "road" if a % (4 * spacing) == 0 else "street"
        out.append('road "East %d" %s 0 %d %d %d' % (a, kind, a, size - 1, a))
        out.append('road "North %d" %s %d 0 %d %d' % (a, kind, a, a, size - 1))
    out += ["car-park %d %d spaces=%d" % (square + (CAR_PARK_SPACES,)) for square in parks_at]
    out.append("save")
    return "".join(line + "\n" for line in out)


HOMES_PER_SQUARE = 24  # about 37 dwellings to the hectare, which makes the town about 1.7 km across
ROAD_SPACING = 2  # squares from one road or street to the next; fewer streets leave too little room to park


def main():
    parser = argparse.ArgumentParser(description="Write the commands that build a town.")
    parser.add_argument("--people", type=int, default=PEOPLE, help="from 2,000 to 100,000 (default %(default)s)")
    parser.add_argument("--homes-per-square", type=int, default=HOMES_PER_SQUARE, help="on a square of 80 metres (default %(default)s)")
    parser.add_argument("--road-spacing", type=int, default=ROAD_SPACING, help="squares from one road to the next (default %(default)s)")
    args = parser.parse_args()
    if not 2000 <= args.people <= 100000:
        parser.error("--people needs to be from 2,000 to 100,000")
    if not 1 <= args.homes_per_square <= 100:
        parser.error("--homes-per-square needs to be from 1 to 100")
    if not 2 <= args.road_spacing <= 20:
        parser.error("--road-spacing needs to be from 2 to 20")
    sys.stdout.reconfigure(newline="\n")
    sys.stdout.write(build(args.people, args.homes_per_square, args.road_spacing))


if __name__ == "__main__":
    main()
