# The .cvsn scenario format, version 3

A binary file holding a town, its people and a disease. `Scenario.cpp` reads and writes it for both the editor and the
simulation. Version 1 was the text format of the first CovidSim, which this version recognises but cannot open.

Whole numbers are unsigned with the lowest byte first (`u8`, `u16`, `u32`). `real` is a 64-bit IEEE 754 number, also
lowest byte first. `text` is a `u16` length in bytes, then that many bytes of UTF-8.

## Header, 16 bytes

| Offset | Type | Contents |
| --- | --- | --- |
| 0 | 4 bytes | `CVSN` |
| 4 | u16 | Format version, 3 |
| 6 | u16 | Spare, 0 |
| 8 | u32 | Number of bytes after the header |
| 12 | u32 | CRC-32 of the whole file, counting these four bytes as zeros |

## Sections

The rest of the file is a list of sections: a 4-letter tag, a `u32` length, then that many bytes. A program skips any tag
it does not know, and uses the default values for any section that is missing.

| Tag | Contents |
| --- | --- |
| `INFO` | text name, u32 people, u32 days, u32 grid size |
| `DISE` | text name, real infection radius, real infection chance, u32 shortest latent time, u32 longest latent time, u32 mean infectious time, u32 its standard deviation, u32 immunity time, real chance of losing immunity |
| `DATA` | text population pyramid, text ethnicity distribution, text adult medical data, text child medical data |
| `BLDG` | u32 count, then for each building: u8 type, u8 size, u32 x, u32 y, u32 staff, u32 capacity, u16 opens, u16 closes. Types are numbered as in `Scenario.h`; 24, a police station, is the newest, and an older program refuses a town with one. A police station is always open, whatever its hours. 25 is the prison, which the simulation makes for itself: a file that holds one is refused |
| `STOP` | u32 count, then for each station: u8 number of transport types, that many u8 types, u32 x, u32 y, u32 staff, u32 capacity |
| `LINE` | u32 count, then for each line: text name, u8 transport type, u8 red, u8 green, u8 blue, u8 loop, u32 number of stops, that many u32 positions in the station list |
| `AGES` | u8 number of age bands, then that many reals: the share of people in each |
| `AIR ` | real indoor multiplier, real outdoor multiplier (the second was added in version 3; older files have only the first) |
| `CARS` | real share of households with a car, real share of those with a second, real share of grown-ups who can drive, u32 seats, real speed in kilometres an hour, u32 furthest walk, real chance of a lift from the household, real chance of a lift from a friend, u32 most minutes a driver goes out of their way. Left out when every setting has its usual value, and a file without it is a town without cars |
| `PARK` | u8 whether parking is limited, real share of houses with a drive, u32 spaces on a drive, real spaces along 80 metres of street, real the same of road, u32 spaces beside a building where there are no roads, reals spaces for each member of staff at work (on a shift), school and hospital and for each visitor elsewhere, u32 furthest walk from home, u32 furthest walk from anywhere else, u32 full places tried. Left out when every setting has its usual value |
| `BHVR` | u8 behaviour model |
| `HLTH` | u8 number of age bands, then that many reals for the chance of needing a hospital bed, that many for the chance of dying, then real death multiplier without a bed, real how much less a patient in a bed spreads it, real how far through the illness someone is admitted |
| `GRDN` | u32 number of buildings, then one bit for each, least significant bit first, saying whether that house has a garden |
| `MEET` | real chance that the most sociable person asks friends along. Left out when it is 0, and a file without it is a town where nobody does |
| `TRVL` | u8 whether people leave in time for clubs and meet-ups, u8 whether they leave early for work and school, u8 whether they walk with purpose, u32 minutes between pauses, u8 whether transport goes at real speeds. Left out when every setting has its usual value, and a file without it is a town where people travel as they always did |
| `GOVT` | u8 kind of government, u8 number of lockdown levels, that many reals for the weekly cases that bring in each, that many reals for the share of hospital beds in use that does, u32 fewest cases that bring in level 1, u32 days before easing, u8 number of measures, then a u8 for each: the level it comes in at, or 0 for never; reals for compliance and share of cases found; u32 days before a case is reported; reals for key workers, how much a mask protects others, and its wearer, how much hospital equipment protects, sets of it in store and delivered each day for each of the staff; u32 days before deliveries start, u32 day a vaccine is ready; reals for doses a day, uptake, protection against catching it and against falling badly ill; u32 days before a dose works |
| `ROAD` | u32 count, then for each road: text name, u8 type, u8 who may use it (1 on foot, 2 cars and 4 buses, added up), real most kilometres an hour or 0 for no limit, u32 number of squares it goes through, that many pairs of u32 x and y. Each square is straight across or straight up from the one before. Roads join only at squares that are in both their lists. Left out when there are no roads |
| `DOOR` | u32 count, then for each door that somebody chose: u32 x and y of the building or station, u32 x and y of the square of road it opens onto. Every other door is on the nearest road that people can walk along. Left out when there are none |
| `CPRK` | u32 count, then for each square where the number of parking spaces was chosen: u32 x, u32 y, u32 spaces. Left out when there are none |
| `CHNG` | u32 count, then for each change during a run: u8 kind (0 a road closes, 1 it reopens), u32 minutes since the start of the run, text name of the road. In any order. Left out when there are none |
| `SLOW` | u32 count, then for each time that a road is slower than usual: text name of the road, real share of the usual speed that is left (0.01 to 1), u32 minutes since the start of the run when it starts, u32 the same when it ends, u8 which part (0 the whole road both ways, 1 from one of its junctions to another for traffic going that way, 2 both ways between them), u32 x and y of the first junction, u32 x and y of the second (all four 0 for a whole road). In any order, and they may overlap: the slowest counts. Left out when there are none. All of them belong to the scenario: what a government or a director does during a run is not saved here |
| `BEDS` | u32 count, then for each hospital with beds kept for patients: u32 position in the building list, u32 beds. Patients can use only these, and staff take up none of them. In a hospital that is not listed, patients and staff share the capacity. Left out when there are none |
| `APRV` | u8 whether approval is on, u8 number of parts, that many u8 for whether each moves, u8 number of choices, that many reals for how much each depends on approval, that many for how much on fear; reals usual level, spread, drift, lopsidedness, trust lost by a reversal and gained by steadiness; u32 days that is judged over; reals trust lost with no hospital bed for someone close, and across the town, worry from the visibly ill, from reported cases, the share of the town at which each is at its most, and from someone close, patience, money lost, money covered, fairness; u32 days fairness looks back over; reals mix, furlough and how fast hardship fades. Then two reals added later: how likely the most frightened are to stay off work or school, there only if it is not 0.005 or the next one is there; and how likely they are to wear a mask unasked, there only if it is not 0.3. Left out when every setting has its usual value. The parts and choices are listed in `ApprovalSettings.h` |
| `CRIM` | u8 number of switches and a u8 each (whether offences happen and are counted, then whether breaches, effects, wariness, police, rule fines and prison are on; up to seven are read, and those left out keep their usual values, which is off for all but prison); u8 number of offences, then three lists of that many reals: the chance a day of intending each, of its being reported, and of police writing it down; u8 count of other numbers and that many reals, in the order `each_number` gives in `CrimeSettings.cpp`; numbers left out, as in a file from before police, keep their usual values. Left out when every setting has its usual value. The offences are listed in `CrimeSettings.h` |
| `MONY` | u8 whether households have budgets, u32 days without pay before the benefit, u8 number of reals, then that many: the wages for office, health, school, police, transport, other, shop and venue jobs; rent; needs for a grown-up and a child; wants for a grown-up; savings at the start and their spread; the cushion; how long feelings take; the benefit; sick pay; the chance of finding a job; the share of outings cut; the pension, which is left out when it is 0. Numbers left out keep their usual values. Left out when every setting has its usual value |
| `LIFE` | u8 whether children live with their brothers and sisters, u8 number of reals, then that many: the share of grown-ups under 65 who want work, and of those 65 and over. Numbers left out keep their usual values. Left out when every setting has its usual value |
| `BENE` | u8 number of switches and a u8 each (whether benefits are on, then whether low pay, child, lost job and pension top-up are); u8 number of reals and that many: the allowances for one, a couple and a further adult, the amount for a child, the share of rent paid, the work allowance, the taper, the savings at which it starts and stops counting, how much it counts, the share of homes that claim, child benefit for the first and each further child, the pay at which that starts and finishes shrinking, lost job pay, and the pension top-up for one and a couple; u8 number of u32s and that many: the days pay is averaged over and the days of lost job pay; u8 number of benefits the government is told of (low pay, child, lost job, pension top-up), that many u8 levels at which each is raised, and that many reals added while it is. Numbers left out keep their usual values. Left out when every setting has its usual value |

`GOVT` is left out when every setting in it has its usual value, which means no government. The kinds of government and
the order of the measures are listed in `GovernmentSettings.h`.

Times are in minutes unless they say otherwise. The numbers for each building, size and transport type are listed in `Scenario.h`. Places that are
open to the sky (parks, playgrounds, sports grounds and nature reserves) use the outdoor multiplier rather than the
indoor one, and need nobody to work in them, so they stay open when everything else shuts.

Several homes may be on one square: they are listed one by one in `BLDG` like any others, and share the square's door.
Nothing else can share a square, and a home that does has no staff, hours or size of its own. The layout is the same as
before, so there is no new version, but a program from before this refuses such a file ("Two things are on the same
square").

## Changing the format

- A new kind of information goes in a new section. Older programs will skip it.
- Any change to an existing section needs a higher format version, and code to go on reading the old one.
- Building and transport types may be added at the end of their lists, but never renumbered.
