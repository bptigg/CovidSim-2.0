# CovidSim-2.0

https://trello.com/b/c4wwBb68 Trello board


Current Issues:
- Button selection at zoom levels other than one when the camera has been moved, is intermitant (FIXED)
- For some unknown there is a hard limit at 1667 buttons (FIXED)
- Performance issues as number of buttons increases 


## Building and testing the simulation

On Windows, open `CovidSim/CovidSim.sln` in Visual Studio. With CMake, on Windows or Linux:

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

A scenario is a binary `.cvsn` file holding the town, the people and the disease. [Shared/FORMAT.md](Shared/FORMAT.md) describes it. The `cvsn` tool, built alongside the simulation, makes and changes them:

```
cvsn new flu.cvsn people=5000 days=60 disease=flu
cvsn show flu.cvsn
cvsn set flu.cvsn disease.infection_chance=0.0002
CovidSim --scenario flu.cvsn --seed 1
```

The simulation does not use a scenario's buildings or transport yet, and the editor cannot save or open scenarios yet.

## Speed and checks

`make benchmark` times the simulation at several town sizes. GitHub builds and tests every change to the simulation on Linux and Windows.
