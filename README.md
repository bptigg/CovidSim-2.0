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

The program takes `--seed` and `--days`. The same seed gives the same run, for example `CovidSim --seed 1 --days 21`.
