# Council 8: network classes, memory and a changing network (26 December 2026)

Seven members (C++, routing, transit, data, testing, sandbox, skeptic), all Sonnet. All seven agreed.
Sizes are estimates to be measured. Nothing here is built yet.

## Classes
- `route_graph` with one shared Dijkstra; `road_network` (one each for foot, car, bus) and `transit_network` on top. No merged graph, nothing called plain `network`.
- First rename `road_map::network()` / `networks()` to `part()` / `parts()`.
- Graph and both networks end up in `Shared/` so the editor uses what the sim runs, moved there after the identical-output steps. Snapshot store, caches and `person_memory` stay in `CovidSim/Source`. Every build file updated.
- Snapshots never change once published. Route caches sit outside them.

## Memory
- Per person: 16 entries of 12 bytes (key, learned, value, kind, source) and a `shared_ptr` to the last snapshot heard about (the owner's "ptr"). About 10 MB at 50,000.
- Keys are road squares or ids never reused, issued in load and event order. Never node numbers or addresses.
- Same kind and key overwrites. Otherwise evict expired, then least trusted, oldest, lowest slot. No random draws.
- Nothing is allocated when the feature is off.

## RAM
- One 256 MB route cache for all users and versions (today up to 256 MB for each of three). Target 384 MB for routing and memory in total.

## When the world changes
- Events apply at one fixed point in the tick.
- Closure or delay: new costs, same shape. Road or line added or removed: new shape.
- A version is freed when nobody holds it. At most 16 believed versions; past that, holders of the oldest move forward by publish number ("heard late"), and the count is shown.
- A closed road stays in the shape at infinite cost, so doors do not move.
- A closure bars travel along a road, not stepping across it. A walker with no road way goes over open ground to the door, never along the closed stretch (counted). A trip is dropped, and counted, only if the destination cannot be reached at all.
- After a closure buses never fall back to a straight line: they divert, or the stop is skipped or the service suspended. Stops never joined by road keep today's fallback.
- People finish the stretch they are on, then replan. A vehicle's leg is split at the next junction so it cannot jump. Riders on a removed line leave at the next stop.

## Fares and choosing a journey (owner)
- Route finding proposes a few candidate journeys (for example fastest, bus only, fewest zones, walk) and knows nothing about money.
- A separate step for each person chooses, weighing time, fare, car running cost, crowding, habit and money. Fares are zonal. Built in the fares step, not before.

## Order of work
1. Move today's code into the classes with identical output (compared on each operating system separately).
2. Change events and versions.
3. Integer costs: output changes, declared and re-baselined.
4. District overlay.
5. Memory and beliefs.

Tests to include: same output with a two-row cache; old snapshots freed after their last holder; no id reused; a change while walking, driving, waiting and riding strands nobody and makes nobody jump; save and reload keeps ids; features off gives identical output.

> 14:28: the owner reopened "route finding knows nothing about money" (zone charges). See Council 9.
