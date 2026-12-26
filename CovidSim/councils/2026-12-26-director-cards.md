# Event card catalogue (60)

No director, card reader or owners exist yet, so no card can be played today. NOW means the effect itself is already in the stage-8 code and waits only for those. Every other tag names a mechanism still to be built:
SLOW slowdown layer | SHUT shut one chosen place, with an owner | HOURS change opening hours in a run | BEDS change hospital capacity in a run | WEATHER weather that changes in a run | TRANSIT change a line's service | STAFF send chosen staff home | GATHER invite people to a one-off event | HOME keep people in | NEWS people hear and react | STOCK delay a supply | VISIT people from outside

What the code does today:
- A closure shuts a whole named road, to walkers as well as vehicles. Closing it for vehicles only is not possible.
- There are no slowdowns.
- Shutting places works only by kind of place, by government order, and is reset every day. Without a government, pupils and staff would still go in to a shut school.
- Weather is drawn once, at the start of a run, and never changes. It has no fog, snow or ice, and does not affect traffic.
- Time between buses and trains is fixed. A bus line stops only when closures leave it fewer than two stops; trains are never affected.
- A place stays open with one member of staff in, so STAFF alone rarely shuts anywhere.
- There are no surgeries, chemists, libraries, halls, care homes or hotels.

`*` A surprise: until people have memory, everyone knows of it at once.

name | effects | length | build/peak/rest | NOW or needs

## 1a Road closures (7)
1 Bridge closed for inspection | closure | 3-7 days | build | NOW
2 Night resurfacing | closure, nights only | 1-3 nights | rest | NOW
3 Riverside path flooded | closure (footpath) | 2-4 days | build | NOW
4 Burst water main* | closure | 1-2 days | peak | NOW
5 Fallen tree* | closure | 4-12 hours | peak | NOW
6 Underpass floods* | closure | 3 hours | peak | NOW
7 Gas smell, street cordoned* | closure, shut a place | 2-4 hours | peak | NOW for the road; SHUT for the shops

## 1b Slower roads (13)
8 Road works, one lane | slowdown | 3-14 days | build | SLOW
9 Broken-down car | slowdown, one direction | 1-2 hours | build | SLOW
10 Slow vehicle: tractor or heavy load | slowdown | 1-2 hours | build | SLOW
11 Heavy delivery blocks the high street | slowdown | 2 hours | build | SLOW
12 Lorries diverted through town | slowdown on the main road | 1 day | build | SLOW
13 Parked cars line the lane | slowdown | half day | build | SLOW
14 Queue outside the petrol station | slowdown | 1 day | build | SLOW
15 Animals on the road | slowdown | 1 hour | build | SLOW
16 Fog on the valley road | slowdown | 6 hours | build | SLOW
17 Icy hill roads | slowdown | 1 morning | build | SLOW
18 Funeral cortege | slowdown | 1 hour | rest | SLOW
19 Collision* | slowdown | 2-4 hours | peak | SLOW
20 Lorry sheds its load* | closure, slowdown on the way round | 2-3 hours | peak | SLOW

## 2 Places shut or changed (9)
21 School boiler failure | shut a place | 1-3 days | peak | SHUT
22 Power cut in the shops | shut a place (several close together) | 4 hours | peak | SHUT
23 Pub, cinema or theatre closed for repairs | shut a place | 3-21 days | rest | SHUT
24 Playing field waterlogged | shut a place | 2-4 days | rest | SHUT
25 School training afternoon | shut a place at noon | half day | build | HOURS
26 Card machines down, shops close early | shut a place early | 1 day | build | HOURS
27 Factory line stops early | shut a place at midday | half day | rest | HOURS
28 Late shopping before Christmas | shut a place later than usual | 1 week | build | HOURS
29 Hospital ward closed by a leak | shut part of a place | 1 week | peak | BEDS

## 3 Weather (5)
30 Hot spell | weather | 3-5 days | build | WEATHER
31 First warm weekend | weather | 2 days | peak | WEATHER
32 Wet week | weather | 3-7 days | rest | WEATHER
33 Cloudburst | weather, closure (low road) | 2-3 hours | peak | WEATHER
34 Snow day | weather, slowdown, shut a place (schools) | 1-2 days | peak | WEATHER, SLOW, SHUT

## 4 Buses and trains (6)
35 Bus drivers short, fewer buses | transit service | 3-10 days | build | TRANSIT
36 Last evening buses cut | transit service | 1 week | build | TRANSIT
37 Bus line off for the day | transit service | 1 day | peak | TRANSIT
38 Rail signal fault | transit service | 1 day | peak | TRANSIT
39 Weekend rail works, buses instead | transit service | 2 days | build | TRANSIT
40 Extra buses | transit service | 1 week | rest | TRANSIT

## 5 Staff (2)
41 School short of staff, early finish | staff absent, shut a place early | 3 days | build | STAFF, HOURS
42 Hospital shifts short-handed | staff absent | 3-7 days | build | STAFF, and care that depends on staff numbers

## 6 Gatherings (8)
43 Summer fete in the park | draw people to a place | 1 afternoon | peak | GATHER
44 Big match at the ground | draw people to a place, slowdown | 3-4 hours | peak | GATHER, SLOW
45 Bonfire night or lights switch-on | draw people to a place | 1 evening | peak | GATHER
46 Procession or charity run | closure, draw people to a place (where it ends) | 2-4 hours | peak | GATHER
47 Wedding and reception | draw people to a place (church, then pub) | 6 hours | peak | GATHER
48 Funeral and wake | draw people to a place (church, then pub) | half day | rest | GATHER
49 Religious festival | draw people to a place (of worship) | half day | peak | GATHER
50 Funfair in the park | draw people to a place, slowdown | 4-10 days | build | GATHER, SLOW

## 7 Staying in, and news (4)
51 Water off, street waits in | keep people home | 4 hours | rest | HOME
52 Big match on the telly | keep people home | 1 evening | rest | HOME
53 Shortage rumour | news/rumour, draw people to a place (supermarket) | 1-2 days | peak | NEWS, GATHER
54 False "shop closed" post | news/rumour | 1 day | build | NEWS

## 8 Supplies (3)
55 Protective equipment arrives late | supply delay | 3 days | build | STOCK (hospital store exists; only with a government that has ordered it)
56 Vaccine delivery late | supply delay | 2-5 days | build | STOCK (daily doses exist; only with a government that is vaccinating)
57 Thin shelves at the supermarket | supply delay | 3 days | build | STOCK (shops hold no stock yet)

## 9 Visitors (3)
58 Coach party in town | visitors | 3-4 hours | build | VISIT
59 Bank holiday day-trippers | visitors, slowdown | 1 day | peak | VISIT, SLOW
60 Day visitor who is unwell | visitors | 1 day | build | VISIT, and only if the scenario lists it

## Card file fields
- **Identity:** id, name, paper text, modes allowed, phase.
- **When:** months, weekdays, start hours, weather.
- **Choice:** weight, cooldown, most per run, clash group.
- **Target:** road or place type, tags, how many. Never a town's own names; skipped and logged if nothing fits.
- **Effects:** a list, each with kind, target, strength range, start offset and duration range.
- **People:** share and ages invited or affected.
- **Notice:** surprise or announced, with lead time.
- **Follow-ons:** card id, chance, delay. Drama mode only.
- **Requires:** mechanisms, or a scenario's say-so. If missing, the card is skipped and the log says why.

An unknown field or effect stops loading and names the line. A new card built from existing effects needs no code; a new kind of effect does.

## Note from the council

Roads and places have no tags yet, so cards for a bridge, riverside path, underpass or low road (1, 3, 6, 33) need
scenario tags; a town without them skips those cards. "Deal nothing" is a valid rest.
