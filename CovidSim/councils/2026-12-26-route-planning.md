# Council 7: route planning and a dynamic graph (26 Dec 2026)

Seven members, three rounds, all agreed.

## Owner
- People may know a line or road is busy, but only from limited, out-of-date information.
- A saved route inside a longer trip should be reused.
- The graph must be dynamic and respond to updates in the world.

## Graph
- District overlay (customizable route planning): shortcuts between district edge junctions. A change recomputes only
  the districts it touches; adding or removing a road rebuilds only those.
- One change event from the world (what, where, when): road closed or reopened, added or removed, delays, service
  changes. Graph, caches and published feed listen to it. Changes apply at a fixed point in the tick.
- Costs become whole numbers first (converted where they are computed), with a stated tie-break. The overlay must then
  give the same cost and path as plain Dijkstra, before and after every kind of change, whatever the cache history.
- No route data is saved in scenarios.

## Knowledge
- The true graph holds current costs. People never plan on it directly.
- They plan on an announced layer (the road layout and published news as last heard) plus a small per-person list of
  what they have seen or been told. Nobody swerves round a closure they have not heard of: they find it when they
  reach it and replan from that junction. (Today's next-square lookup would react at once, so it has to change.)
- Sources: own trips (most trusted), friends and household, a live app for a share of people, late news. Facts age out.
- Switch only for a clearly better option. Replan at departure, when left behind, or at a closure.
- Fear of crowds follows reported cases.

## Memory object (owner, 26 Dec)
"Agents only act on what they know so we should update agents with like a memory object."
- Each person has one memory object, and it is the only thing their choices read about the changing world.
- General, not only for routes: roads and lines now; venues, news, people known to be ill and government rules later.
- Each entry: what, where, value, when learned, source. A fixed number of entries, so memory and run time stay bounded
  at tens of thousands of people; the oldest and least trusted go first.
- Large things, such as the road network as last heard of, are not copied per person: the memory holds a pointer
  (or version number) to a shared, unchanging snapshot (owner). A snapshot is freed when nobody refers to it.
  A person's own differences stay in their list.
- Head's proposal for details, to be checked when built.

## Later and view
- Buses and trains first. Road traffic jams last (a per-stretch multiplier, default 1, is left ready).
- Every part is off by default and off means identical output. Paired-seed tests.
- The player sees the truth by default, with a switch to what people believe (with its age). The switch changes nothing.
  Head's choice on a 4 to 3 split; the owner may change it.

## Build order
1. Change events and a road version, with road closures.
2. Whole-number costs, then the district overlay; count tables built, wipes and routing time.
3. Record waits and crowding.
4. Beliefs, habit and choice.
5. Friends, app and news.
6. Road congestion.
