# CovidSim-2.0

https://trello.com/b/c4wwBb68 Trello board


Current Issues:
- Button selection at zoom levels other than one when the camera has been moved, is intermitant (FIXED)
- For some unknown there is a hard limit at 1667 buttons (FIXED)
- Performance issues as number of buttons increases 


## Building and testing the simulation

Build with CMake, on Windows or Linux. The Visual Studio project `CovidSim/CovidSim.vcxproj` (and its solution) is out of date and leaves out most of the newer source files. CMake does not build the `calibrate` tool, which fits the disease figures; only `make` does.

```
cmake -S CovidSim -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Or with plain GNU make, on Linux or WSL:

```
cd CovidSim
make
make test
make run ARGS="--seed 1 --days 21"
```

The program takes `--seed`, `--days` and `--people`. The same seed gives the same run with the same build, for example `CovidSim --seed 1 --days 21 --people 200`. Different compilers can turn the same seed into different runs.

## Scenarios

A scenario is a binary `.cvsn` file holding the town, the people and the disease. [Shared/FORMAT.md](Shared/FORMAT.md) describes it. `cvsn`, built alongside the simulation, is the command-line editor for them:

```
cvsn edit town.cvsn                 # edit by typing; help lists the commands
cvsn map town.cvsn                  # draw the town and its transport lines in letters
cvsn new flu.cvsn people=5000 days=60 disease=flu
CovidSim --scenario town.cvsn --seed 1
```

Commands can also come from a file, which builds the example town:

```
cvsn edit market-town.cvsn < Scenarios/market-town.txt
```

A town of 10,000 comes with it, written by `Scenarios/make_town.py` (Python 3, no packages), which can make one of
2,000 to 100,000 people; see "The base town" in [CovidSim/MODEL.md](CovidSim/MODEL.md):

```
cvsn edit base-town.cvsn < Scenarios/base-town.txt
python3 Scenarios/make_town.py --people 2000 > small.txt
```

`homes 3 4 3,2,1,4` puts several homes on one square. A town can also ask for children to live with their brothers and
sisters (`set homes.families on`), for some grown-ups not to want work (`set work.share 0.77`, `work.share_over_65`) and
for a pension for those over 65 without it (`set money.pension 1.1`).

`cvsn script town.cvsn` does the reverse and prints the commands that rebuild a town, so that scenarios can be compared in git.

People in a scenario live in its houses, work or go to school on their own hours, and go out when they feel like it: `set behaviour timetable` turns that off and leaves only work, school and home, so the two can be compared. Buses and trains run along the lines, and people catch them when that beats walking, changing lines where they must. A crowded vehicle spreads the disease as a crowded room does. `set cars.owned 0.78` gives that share of households a car, which they drive to anywhere too far to walk, giving lifts to their household and friends; nobody has one otherwise. People who fall badly ill are taken into hospital if there is a bed, where they spread it less and are less likely to die; the run records how many are in hospital and how many have died. People have friends in other households, call on them, and belong to clubs that meet every week; with `set meet_ups 1` they also ask each other along to the pub or the park. People set off when they are due unless a town says otherwise: `set travel.leave_in_time on`, `travel.leave_early_for_work`, `travel.walk_with_purpose` and `travel.real_speeds` get them there on time, and `punctuality town.cvsn` says who was late and why. How catching each kind of gathering is follows from where it meets and how loud it is. `CovidSim/MODEL.md` explains how the disease spreads and where the figures come from. A town can be given a government, `set government rules`, that brings in masks, hospital equipment, closures and lockdown as cases rise and lifts them as they fall, and vaccinates once there is a vaccine; the run then records its level, the equipment left and the vaccinated, and `governments town.cvsn` compares governments, and each measure alone, on the same town. Parks, playgrounds, sports grounds and nature reserves are open to the sky: the disease spreads far less readily in them than in a room, and since nobody has to work in them they stay open when everything else shuts. A house can be given a garden, `place house 2 3 garden`, and people with one go out to the open spaces less often. The graphical editor cannot save or open scenarios yet; it is meant to be built on the same code as `cvsn`, in `Shared/Editor.h`.

## Looking at a run

A run writes its figures to `Output/<date and time>/`. `CovidSim/Tools/dashboard.py` draws them as one HTML file that
opens in any browser, on a phone too, and needs no network. It needs Python 3 and nothing else:

```
python3 CovidSim/Tools/dashboard.py                        # the latest run under Output/
python3 CovidSim/Tools/dashboard.py "Output/30.12.2026 10.00.00" -o town.html
python3 CovidSim/Tools/dashboard.py first-run-folder second-run-folder    # two runs on the same axes
```

On Windows type `python` or `py` for `python3`. Without `-o` the page is `dashboard.html` in the (first) run's folder. It
shows infections, an estimate of R, deaths and hospital, where people caught it, what the government ordered, approval,
money, crime and a map of squares, leaving out whatever was off. It reads four files that every run writes for it:
`run.csv` (which run it was), `places.csv`, `infections.csv` (when, who, what kind of place, which square) and, with a
government, `events.csv` (each change of its orders, benefits included). One run is one roll of the dice, so compare several seeds before
believing a difference.

## Speed and checks

`make benchmark` times the simulation at several town sizes, and a town of 50,000 made on the spot (needs `python3`). GitHub builds and tests every change to the simulation on Linux and Windows.
