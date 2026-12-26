# Council 4: roads, paths and world features (26 Dec 2026)

Owner's framing: an infection model in a sandbox city builder. Seven members (Sonnet): town planning, transport,
epidemiology, performance, editor, game design, skeptic. Three rounds. All seven accept everything below.

## Network
- Roads, streets and footpaths stored as lines and junctions, saying who may use each and how fast. Buildings get a
  door onto one. The infection grid stays as it is.
- One cached route and travel-time calculation for walking, cars, buses, lifts, leaving on time and choice of
  destination. Before transport fares and timetables. Delete the old unused A* once nothing calls it.
- Rivers and railways crossed only at bridges or crossings; cut-off places are reported.
- "Lay roads for me": seeded, previewed, saved as editable lines; never changes user-drawn or locked lines.
- Text commands and opening/saving scenarios in the visual editor first (it reportedly cannot), then drag-to-draw.
- Towns with no roads run exactly as now. Measure paired seeds with and without; roads land before the one refit.

## Areas and live changes
- Zoning (what gets built) and pedestrianisation (who may use the streets) are separate layers that can overlap.
  One painting tool, saved with the town.
- Pedestrian zones: cars park at the edge, buses optional, emergency trips pass. No invented popularity bonus.
  The old editor's "walking zone" brush is unused by the simulation and becomes this.
- Mixed zoning: a brush filling squares with set shares of homes, shops and work, one building per square.
- Any road can be closed or reopened mid-run, by the user or a rule, optionally at set hours; people reroute, those
  on it finish the stretch.
- Nearer jobs, schools and friends as settings, off by default (today they are not chosen by distance, per one member).

## Seeing results
- Compare two layouts on the same seeds, many seeds, with the spread shown.
- Named districts, reporting only, saying whether counted by home or by place of infection.
- Outdoor cafe/pub seating with real capacity and outdoor air, after pedestrian zones and the refit.
  Drawing the tables alone can come earlier.

## Outside world (off by default, own random stream so "off" is identical)
- Gateways: airports, ports, stations, roads out; each has arrivals a day, an outside infection level over time,
  testing with misses, quarantine, share of services running, open or closed.
- Step 1: returning residents and imported cases. Step 2: residents away, and visitors from a fixed, capped pool
  made at the start (never add or delete people mid-run). Outsiders are not otherwise simulated.
- Owner, after the ruling: the outside infection level follows a basic SIR curve with settings the user can change.
- Fit with it off; report residents, visitors and imported cases separately.
- After roads, live closures and the refit. (The skeptic would allow step 1 at any time.)

## Later
Parking limits, buildings lining streets, traffic jams, lights, lanes, hills.
