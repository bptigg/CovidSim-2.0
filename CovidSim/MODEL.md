# How the disease spreads

This describes what the simulation does and, where a number was chosen rather than measured, says so. Every figure
here is an assumption until it has been checked against real data.

## The shape of it

A person catches the disease from the air they breathe. Two quite different things are going on at once, and the model
keeps them apart because they behave differently:

- **The air of the room.** Breath from everyone in a building mixes into the whole volume and is carried away by the
  ventilation. The risk from this does *not* depend on how many people are in the room: one infectious person puts the
  same virus into the air whether the room is full or empty. It depends on the size of the room and how well it is
  ventilated.
- **The air of the people next to you.** Within a metre or two of someone, you breathe their breath before it has
  mixed into anything. This risk does depend on how many people are around you, because it decides how likely it is
  that one of them is infectious.

Dividing the risk by a building's capacity, as this model used to, was a crude stand-in for the first of these and left
out the second entirely. It made a school of a thousand places safer per person than a house of four, which is why
schools, workplaces and pubs between them accounted for about one infection in a hundred.

## Indoors

For each susceptible person, each minute:

    dose = base x [ infectious in the building / clean air in the building
                  + closeness(type) x infectious in their group / people in their group ]

- **Clean air in the building** is its capacity times the air each person is given by the building regulations times
  the air changes an hour, which together stand in for the volume and the ventilation. It is worked out once when the
  town is loaded.
- **A group** is the handful of people someone is actually among: a class, an office team, a hospital bay, the people
  behind the bar. Everyone with a regular tie to a building belongs to one, fixed when the population is planned.
  Anyone else - a customer, a visitor - is in the common pool.
- **Closeness** says how much of their time people spend within talking distance in that kind of place, and how loudly
  they talk when they do.

The chance of catching it is then `1 - exp(-dose)`, drawn once per person per minute, so a long exposure saturates
rather than running past certainty.

## Cars and lifts

A town has no cars unless its scenario gives it some, with `set cars.owned 0.78` or so, and a town without them runs
exactly as it did before there were any. A household with a car keeps it on its drive or near by (see "Parking"). One person has it at a time,
and whoever takes it keeps it until it is home again. Cars are only for journeys too far to walk comfortably. Someone
with a long way to go and no car asks for a lift: from whoever of their household is setting off that minute, then from
a friend who is, and then from someone at home with nothing on, who makes a journey of it. Asking takes a minute, so in
a town with cars every long journey without one starts a minute late. A lift there is not a lift back.

A car is a place of its own, three cubic metres of shut-up air with everyone in reach of each other, so a minute in it
is five to twenty times as catching as a minute at home with the same people, depending on the size of the house and how many
of them there are. It is **not** scaled by `disease.outside_the_home`: that figure stands for contacts the model leaves
out, and everyone in a car is in the model. Keeping apart from someone, which works in a house, does nothing in a car,
so people who are keeping apart neither give lifts nor take them, except to hospital. Nothing passes between a car and
the street, so someone driving alone can neither catch the disease nor pass it on until they arrive. Cars therefore do
two opposite things: they take people off buses and pavements, and they shut a few of them up together.

Two households share a car only if nobody in it is keeping to a ban on mixing, whether they are at the wheel, already
aboard or asking. The one exception is a friend driving someone to hospital, which no ban stops.

Whoever is waiting for a lift stays where they are, unless the place has shut, by the clock or by order, or they work
there and have finished, in which case they wait outside. A driver who dies or falls badly ill stops where they are and everyone gets out. A car left
somewhere by a driver who is no longer with it is put back outside its house at four in the morning, which stands for
somebody fetching it.

Every figure here is an assumption, those for owning and driving included, and needs checking against the National
Travel Survey. `cars.drivers` is the share of grown-ups who can drive in households that have a car, and at least one of
them always can.

### Parking

There is a limit on where cars can stand, in every town that has cars, unless its scenario says `set parking.limits off`. With no limits and no
roads closed, a town runs exactly as it did before there were any. **Every number here is a placeholder with no source**,
and each is a setting:

| Spaces | How many | Who for | Setting |
| --- | --- | --- | --- |
| on a drive | 1, at every house | the household | `parking.drives` (the share of houses that have one), `parking.drive_spaces` |
| at the kerb of a street | 10 for every 80 metres | anyone | `parking.kerb` |
| along a road, as against a street | 0 | anyone | `parking.kerb_on_roads` |
| beside each building, in a town with no roads | 4 | anyone | `parking.kerb_without_roads` |
| at work | 0.5 for each member of staff on a shift | its staff | `parking.at_work` |
| at a school | 0.3 for each member of staff | its staff | `parking.at_school` |
| at a hospital | 0.3 for each member of staff | its staff | `parking.at_hospital` |
| at a shop, pub, park and so on | 0.2 for each visitor there is room for | whoever is going there | `parking.at_venues` |

Parts of a space are rounded up. A square that both a road and a street go through counts as road.

**At home.** Every car, second cars too, has a space of its own for the whole run: on the drive, or else at a kerb within 5
minutes' walk (`parking.home_walk`), where nobody else can stand even while it is away. If there is neither, the household does
without that car, and the program says at the end how many did. A car in its own space is at home, and anyone in the household who drives
can take it. If that is down the street they walk to it first, and so does somebody giving a lift, with whoever they are taking if they are
at home as well.

**Anywhere else.** A driver makes for the nearest space that they may use, in a straight line, within 10 minutes' walk (`parking.furthest_walk`),
and only finds out whether it is full when they get there. Whoever else was going there gets out, and the driver tries
the next. After three full ones (`parking.tries`), or with none left to try, they make for the nearest one that really is free, however
far off, as if somebody had told them. If it would be as well to walk from home, or others keep getting there first, they take the car home, go some
other way, and do not try to drive there again until four the next morning. A driver remembers the last three places they found
full, and keeps away from them until four too. Letting people in and out needs no space. The time that a journey
is reckoned to take has the walks to and from the car in it, but not the chance of finding places full.

**Choosing the number.** `car-park 12 30 spaces=40` says how many cars can stand on one square (`remove-car-park`, `car-parks`; `set_car_park` in
`Shared/Editor.h`). Where there is a building it takes the place of the usual number, for the same people: at a house that is its drive, so 0 means it has none. Anywhere
else it is a car park for anyone, in place of any kerb there.

No place ever has more cars in it than it has spaces. The one exception is a car whose driver dies or is taken ill at the wheel, or
that closed roads leave nowhere to go: if there is no space where it stops, it stands there without, is counted, and is
back in its own space at four in the morning. If closed roads keep it from there, it is moved to the nearest free space that it can get to, and
if there is none, stands there until the next night.

**With roads closed,** drivers make for the nearest space that an open road leads to, and nobody sets out for one on a closed road.
A car that is already on the last stretch of its way when that closes may finish it and park there. Cars that are shut in keep their
spaces.

At the end of a run the program prints the spaces of each kind, the most that were taken at once and how many drivers were turned away, the
minutes spent looking for spaces and walking from them, the journeys where the car went home, and the minutes people spent
sharing a car, a bus or a train. Tests follow every car for ten days in five crowded towns, three of them with roads closing and
reopening for the first week, checking each minute that no place is over its limit and no car is lost.

**What it does to the disease**, measured on 26 December 2026 with nothing fitted again. The market town with cars, meet-ups and everything
under "Getting there on time" on, five people ill at the start, 14 days, and the same 20 seeds each time. "Tight" is half the houses with a drive, one space beside each building,
0.1 for each member of staff and 0.04 for each visitor:

| | no limits | the usual limits | tight |
| --- | --- | --- | --- |
| caught it, of 600 | 505 | 494 (11 fewer, give or take 14) | 501 (4 fewer, give or take 23) |
| journeys by car | 15,163 | 15,254 | 15,021 |
| drivers turned away | 0 | 134 | 3,392 |
| journeys where the car went home | 0 | 0 | 122 |
| minutes people spent sharing a car | 37,920 | 38,137 | 36,063 |
| minutes people spent on buses and trains | 34,899 | 35,419 | 35,538 |

Neither difference can be told from chance, so nothing here says that parking changes how the disease spreads. In the market town the usual limits
hardly bite. With a drive at every house, a first car never runs short at home.

**Speed.** Three days of a town of 10,000 with 0.78 of households owning a car took 1.8% longer with the usual limits than with none, and 0.7% longer in one very
short of spaces, over three seeds each. The aim was under 5%.

## Outdoors

Out in the town the air is unbounded: there is no room to fill, so only the second term exists. The one thing that
matters is how long two people are actually near each other. The grid only says which square someone is on, and a square
is far wider than a breath carries, so two people on the same one are usually nowhere near each other. Each pair's dose
is weighted by the chance that they are:

    share = pi x radius^2 / (the area of the squares looked at)

The squares looked at are the person's own when it is wider than twice the radius, and otherwise a block just big enough
to hold the circle. With a 2 metre radius and 80 metre squares the share is about 0.002. Over everyone nearby this comes
to how thickly people stand times the area of the circle, whatever size the squares are.

What the model does not do is ask how fast people are moving. Someone standing in a queue and someone hurrying past are
charged alike, so a crowd waiting outside a closed pub is safer here than it would really be. If people really were
scattered at random over the square, speed would not change the average: walkers pass more people, for less time each.

## Where the figures come from

The one number that is measured rather than chosen is the household attack rate: in a house of four with one case and
nobody keeping apart, about 30% of the household catch it, with reported figures spanning 20% to 43%. The single
overall scale of the disease is fitted to that, in a closed test of one household, and then held still. Everything else
is set as a ratio to it.

R0 is **not** fitted. It is read out of a free-running town afterwards, along with where people caught it, and both are
treated as checks on the model rather than as targets. If R0 comes out wrong, what is wrong is the structure - the
hours people spend together, the groups they mix in - and not the scale of the disease.

The split of infections between settings is the other check. Roughly, a believable epidemic should put a quarter to a
third of its infections in homes, a fifth to a third in workplaces and schools, a tenth to a fifth in pubs, cafes and
restaurants, a twentieth to a seventh in hospitals and care settings, a few percent on public transport, and under a
tenth out of doors - of which parks themselves should be well under one percent.

## What the model knows it is missing

Fitting the disease to households alone gives a town an R0 near one, and no epidemic happens. The reason is not that
the disease is too mild but that a simulated person meets far fewer people than a real one: there are no corridors or
queues, no classrooms within a school, no parties, no standing about after the match, no colleagues leaning over a
desk. Rather than make households more catching than they are measured to be, everything outside the home is scaled
by one figure, `disease.outside_the_home`, fitted so that a town reproduces the R0 that was observed. It currently
stands near thirty, which is an uncomfortable number and an honest one: it is the size of what the model leaves out,
written down where it can be seen, and it should fall towards one as the missing contacts are added.

With stage 8 merged, measured on 26 December 2026 before meet-ups allowed for cars and buses, and nothing refitted, the closed household test gives 30.3 to 30.5% at
an `infection_chance` of 7.5e-5. The market town, with no government, gives (shares from ten runs of 60 days started by
five cases, R0 from 24 runs of one round started by fifty, `outside_the_home` at 28):

| | neither | cars (0.78 of households) | meet-ups | both |
| --- | --- | --- | --- | --- |
| R0 | 3.56 ± 0.17 | 3.95 ± 0.22 | 3.72 ± 0.18 | 4.01 ± 0.20 |
| at home | 27% | 26% | 26% | 24% |
| at school | 46% | 52% | 51% | 52% |
| in hospital | 19% | 15% | 16% | 17% |
| at work, in shops, pubs, cafes and the like | 6% | 6% | 5% | 5% |
| on public transport | 1.8% | 0.8% | 1.5% | 0.5% |
| in cars | none | 0.6% | none | 0.5% |
| out of doors, all of it in parks and the like | 0.1% | 0.2% | 0.3% | 0.2% |

The street gave nobody the disease in any of the forty runs. That is well under the 3 to 8% out of doors once hoped for,
though parks are under one percent as they should be. It is reported here and not tuned away. School and hospital are too
high and venues too low, as before, and R0 is at the top of the 2 to 4 it should lie in: `outside_the_home` waits for the
one refit at the end.

## Meeting people on purpose

Most of what carries a disease between households is not people happening to pick the same cafe. It is arrangements:
calling on a friend, the Tuesday quiz, choir practice, five-a-side. People have friends, who live in other
households - unless they share a house with them, which is its own kind of household - and they make new ones where
they mix. Clubs meet weekly at a place that suits them, and how dangerous each is follows from where it meets and how
loudly people behave there rather than from any figure of its own: a choir in a hall is the most dangerous gathering
in the town, a running club in the park is close to harmless.

**Friends ask friends along**, in a scenario that says so: `set meet_ups 1`. The figure is the chance that the most
sociable person, about to go somewhere sociable, asks a few people they know, for within the hour or a better time in
the next few days. It is 0 unless it is set, and then every run is what it was before there were any meet-ups. Each
person asked answers for themselves, so illness, tiredness, work and distance all count. Those who accept set off early
enough to get there the way they will really travel (see [Getting there on time](#getting-there-on-time)), may still think better of it, and go home when they have had enough. How many are asked, how much
more an invitation is worth than an idle fancy (six times), and how often people let each other down (up to one time in
five) are guesses, listed at the top of `Meetups.cpp`.

Under a government, whoever keeps to a ban on mixing neither asks, accepts nor goes. What was arranged before the ban, or
at a place since ordered shut, is off at once, so nobody stays in for it. Those who ignore the ban still meet each other.
People sent home from work or school, and members of a club whose place is shut, count that time as free.

What it does to the example market town of 600 people, with `meet_ups` at 1, against the same town without:

| | without | with |
| --- | --- | --- |
| waking hours at home a day | 7.84 | 7.75 |
| hours out a week, not at work, school or in hospital | 8.0 | 8.5 |
| meet-ups each person goes to a week | none | about 0.7, mostly in pairs |
| people each early case infects, `outside_the_home` at 28 | 3.88 (give or take 0.18) | 3.87 (give or take 0.17) |
| share caught at home | 24% | 26% |
| at work, shops and school | 53% | 52% |
| in pubs, cafes and restaurants | 2% | 3% |
| in hospital | 17% | 16% |
| on public transport | 1% | 1% |
| out of doors | 0.2% | 0.3% |

The first two rows and the shares are from ten runs of 60 days started by five cases, and the infections per case from
24 runs of 16 days started by fifty. So meet-ups make little difference to the disease in a town this size, and what was
outside the ranges above before they came still is: too much is caught at school, too little in pubs, cafes and
restaurants and on public transport, and slightly too much in hospital. R0 is also nearer four than three, so `outside_the_home` needs
fitting again, best done once with everything else that changes how people mix, and not for meet-ups alone.

Meet-ups die out as a town grows. With the market town laid side by side to hold 21,600 people, each person goes to
about 0.05 a week. Friends are drawn from the whole town, so in a big one they live too far away to walk to the same pub.

## Getting there on time

Every way of getting about asks one place for the way and how long it takes (`Routes.h`): walking, cars and lifts, buses
and trains, and people choosing where to go. In a town with
no roads, people walk up and across the squares, vehicles go in a straight line, and people judge whether somewhere is
near by the straight line too. In a town with roads all of them go by, and judge by, the way along the roads (see Roads).
Underneath are the roads as each kind of user sees them (`RoadNetwork.h`) and the lines between stops
(`TransitNetwork.h`), which share one search for the quickest way (`Shared/RouteGraph.h`).

Everybody who works out when to set off uses one estimate of the journey (`Travel.cpp`): at the wheel if they have a car to
hand and it is far enough, by bus or train if that is quicker, and otherwise on foot. It counts the longest wait for each
vehicle, but not the chance of a full one, nor of a lift. Four switches decide what people do with it. All are off unless a
scenario turns them on (`set travel.leave_in_time on`), and with all of them off people travel as they did before.

- **`travel.leave_in_time`**, for clubs and meet-ups. People leave with up to ten minutes to spare, more the more
  conscientious they are, and do not turn back once they are off. They turn down a meet-up they could not reach, counting
  from when their shift, club or earlier promise ends.
- **`travel.leave_early_for_work`**, the same for work and school. Staff who are early let themselves in, so a place opens
  when it says it does. Pupils wait at the gate.
- **`travel.walk_with_purpose`**. Every step goes towards the place, and one minute in ten (`travel.pause_every`) is spent
  standing, for kerbs and slower walkers. That is about 1.2 metres a second, against 1.1 with the old wandering walk.
- **`travel.real_speeds`**. Between stops a bus does 20 kilometres an hour, light rail 35, rapid transit 45 and a train 80,
  and the minute at each stop is added to that once. The old figures had the stops in them already, so a bus came to about 6.
  Vehicles are also spread evenly along a line. Before, all those due to start on the way back began together at the far
  end and stayed together, so on a long line with a bus every 10 minutes they could come two hours apart.

With either of the first two on, people also weigh up a bus with the wait for it and do not board one going the wrong way.
The margins and speeds are assumptions, the speeds from memory of timetables, and need checking.

**The record.** `punctuality town.cvsn` says who was late and why. Late is more than five minutes, or never getting there.
It is put down to people (they stayed on somewhere, or left home late) or to the journey (they left when they thought they
should and it took longer). The travel test is that of those who left when a clear-headed estimate said to, at least nine in
ten are on time. The market town over six runs of 21 days, before any of this and with all four on:

| | on time before | after | travel test, after |
| --- | --- | --- | --- |
| work | 1.9% | 99.7% | 99.8% |
| school | 6.9% | 99.4% | 99.7% |
| clubs | 2.2% | 94.2% | 99.7% |
| *with cars and meet-ups:* work | 7.8% | 97.6% | 99.8% |
| school | 7.1% | 99.2% | 99.6% |
| clubs | 12.6% | 92.6% | 99.7% |
| meet-ups | 89.0% | 98.4% | 99.7% |

Before, nearly all the lateness was people leaving when they should have been arriving, by half an hour on average for work.
What is left is mostly people still at something else, such as work that ends as the club begins, and somebody else in the
house having taken the car. People arrive about seven minutes early on average.

**What it does to the disease**, with nothing refitted, from ten runs of 60 days and 24 for R0 as above:

| | off | all on | cars and meet-ups, off | cars and meet-ups, all on |
| --- | --- | --- | --- | --- |
| R0 | 3.56 ± 0.17 | 4.10 ± 0.14 | 3.86 ± 0.21 | 4.26 ± 0.20 |
| at home | 27% | 24% | 25% | 24% |
| at school | 46% | 46% | 49% | 51% |
| in hospital | 19% | 21% | 18% | 17% |
| on public transport | 1.8% | 3.6% | 0.3% | 1.2% |
| out of doors | 0.1% | 0.2% | 0.4% | 0.3% |

R0 comes out higher both times, probably because people spend at work and school the half hour they used to spend getting
there, and it is now above the 2 to 4 it should lie in. That is for the one refit of `outside_the_home` at the end.

It costs next to nothing: a day for 21,600 people with cars and meet-ups takes 20.2 seconds of computing, against 18.8.

## Buses, trains and stations

**How big they are.** The room in a station or vehicle goes by the kinds of transport it is for, and not by how many people
the scenario lets in. Until 26 December 2026 a higher capacity made the room bigger and spread the people in it out. An hour
for 60 people at a bus stop, five of them ill and an `infection_chance` of 0.0004, with the same random draws each time:

| the stop holds | caught it before | after |
| --- | --- | --- |
| 60 | 3 | 2 |
| 100, the usual | 2 | 2 |
| 1000 | 0 | 2 |

Stations at their usual capacity, such as all those in the market town, are what they were. A scenario cannot yet say how
big a station is: `capacity=N` sets only how many it lets in.

**What is written down.** Each run of a town with stations saves two files beside the others. `transport infections.csv` has a
row for everyone who caught it at a stop or aboard something: the minute, the person, the line, the stop (the last one called
at, for a vehicle), the vehicle, and whether they were staff. `transport trips.csv` counts, for each line and each stop, the
trips started, finished, made by car after all, and lost, and how often a full vehicle left someone behind. A trip is lost if
the person changes their mind or dies before the last stop of it; `lost at stop` are those who were already waiting. Being
left behind is not a lost trip in itself. Vehicles have no staff yet, so all the staff in the record work at stations.
Keeping the record draws nothing at random: the market town gives the same curves to the last person as before there was one.

**With and without, seed by seed.** `Tests/paired.h` runs a town with and without something from the same seeds and prints the
average difference, with one standard error. Over 20 seeds of a week, 100 commuters and an `infection_chance` of 0.001,
stations allowed to hold ten times as many people change nothing in any run. With the bus line 54.4 people have still not
caught it, and without it 69.4: 15.1 fewer, give or take 6.8, with 24.6 infections aboard or at the stops.

## Roads

A scenario can hold roads, streets and footpaths: lines through the squares of the town, going straight across or up, each
open to any of people on foot, cars and buses, with a speed limit if wanted. A limit only slows down what would go faster;
cars do `cars.speed` at most, which already allows for corners and lights. Roads join only at squares that both go
through. Every building and station has a door onto the nearest road that can be walked along, unless another is chosen.
Text commands draw, change, list and check them, through functions that a visual editor can call (`Shared/Editor.h`).

Where a town has roads, everyone takes the quickest way along those they may use: shortest on foot, fastest in a car or
bus. Trains, light rail and rapid transit have tracks of their own and go straight. Places that no road joins to the rest
are reported (`cut-off`, and at the start of a run), and people reach them over open ground. Nobody yet avoids traffic or
a busy road. A town with no roads runs exactly as it did before there were any:
69 runs of 23 scenarios came out the same to the last digit.

Measured on 26 December 2026, with a street every four squares each way:

- **Speed.** A town of 10,000 people takes about 10% longer to run than without roads, over six pairs of three-day runs
  (8% to 13%), and about 8% longer once the first day, when the ways are first worked out, is over. The aim was under
  10%, so it is met on average but not every time. Before the last of the work on speed it was 18%
  (17% to 20%).
- **Punctuality.** In the market town, 2.6% of journeys were late against 2.2% without roads.
- **Disease.** Over 12 pairs of 30-day runs of the market town, each begun by one case, 37 people had caught it on average
  against 16, a difference of 20 give or take 16. That is too uncertain to say that roads change it. Nothing has been
  fitted again.

### Closing a road

A scenario can close any road at a set time and reopen it at another (`close-road "High Street" 3 08:00`, `reopen-road`,
`changes`, `remove-change`). The whole road closes, to everyone. It happens at the start of that minute, before anyone moves.
The road stays on the map and doors stay where they are, but nothing goes along it unless another open road runs along the
same squares.

**Everybody knows at once.** From that minute everyone plans by the roads as they really are, wherever they are and whether
or not they have seen the closure. That is not realistic, and it stands until people have beliefs of their own (see "Planned").

- **On foot.** Whoever is part of the way along a stretch of road finishes it to the next junction, then goes another way.
  People can step across a closed road but not walk along it. If no open road leads to the door, they follow open roads to
  the point nearest the door and cross open ground only from there, beside the closed road and not on it. If it is where they start
  that is cut off, they first cross to an open road, and from then on it is the same. They go straight over open ground only when that is no
  more of it than going by road would be, as next door on the same closed street. No walk is ever given up, and each that has to
  leave the roads is counted. One exception: somebody hemmed in by closed roads, at a crossroads of two for instance, takes the
  fewest steps along one that will get them out. The estimate of such a walk can be a few steps short, for going round a closed road.
- **By car.** A driver who cannot get all the way parks at the junction, on a road that is open, that leaves the least to walk,
  walks the rest, and walks back to the car when they next want it, wherever they are, if that is quicker than walking the whole
  way (or up to `cars.out_of_their_way` minutes slower, when they are going home and bringing it with them). If parking short would be no
  quicker than walking, they walk. Passengers do as the driver does, and anyone who sets out from the same place at about
  the same time walks back to the car with them. A car on the move finishes its stretch, then goes round, or parks short.
  A car really is where it was left, day and night. If it is shut in, it stays there and its driver goes without until a road opens.
  It is its driver's until it is home again, so nobody else at home can use it until then. The time a journey is reckoned to take has
  the walks at both ends in it. Only a car whose driver has died or is too ill to fetch it is home by four in the morning, as
  before, and then only once an open road leads there. Nobody makes a special trip to fetch a car they have no use for yet, and
  a lift is never given to somebody waiting where the car cannot reach.
  That is without limits on parking. With them, which is usual, the car makes for the nearest space that an open road leads to instead of a
  junction (see "Parking"). If there is none within reach it goes home, or if it cannot get home either it stops where it is.
- **By bus.** Buses go round by other roads, never across country because of a closure. Stops on a closed road, or cut off by
  one, are missed out; where a line is cut in pieces it keeps the piece with the most stops. With fewer than two stops left
  it stops running. Riders who can no longer reach their stop get off at the next one, or where the bus has to stop, and
  people waiting think again. Buses pick up their line when the road reopens, but may be bunched, and the longest wait
  is worked out again from where they are. Stops that no road ever joined are still reached in a straight line. Trains, light
  rail and rapid transit are not affected.

The program prints how often each of these happened at the end of a run with changes in it. Before people and cars went as
near as they could by road, 160 runs of four versions of the market town, with up to six closures each at random, left nobody stuck
and no bus out of service once every road had reopened. Since then, four runs of ten days of a small town with 24 closures in each lost no car, left nobody stuck
and had every car home again at the end, after about a thousand journeys parked short. With none planned and no limits on parking, 702 runs of 351 versions of 27 towns, with and
without roads and cars, came out the same to the last digit as before.
In the town of 10,000, two long roads closed for a day made no difference to the running time that could be told from chance. What closures do to the disease has not been measured.

### Slowing a road

A scenario can make a road slower than usual for a while: `slow-road "High Street" 0.5 3 08:00 3 10:30` leaves it half its usual speed, both ways,
so that it takes twice as long (`slowdowns`, `remove-slowdown`; `add_slowdown` and `remove_slowdown` in `Shared/Editor.h`). With two of
its junctions after that, as in `... 5 5 20 5`, only traffic going from the first to the second is slowed, and with `both` as well, both ways
between them. `add-junction` makes a junction wherever one is wanted. The share left can be anything from 0.01 to 1. What share road works
or a broken-down lorry would leave is not known here, and none is suggested.

- **Who is slowed.** Cars, and buses on roads. Not people on foot, nor trains, light rail or rapid transit. The speed limit of the road
  stays what it is: the share is of what each vehicle would do there, limit and all.
- **Several at once.** The lowest share counts, never one on top of another. If another road runs along the same squares and is not slowed itself,
  vehicles use that, as they do when a road is closed.
- **Everybody knows at once,** as with closures, and until people have beliefs of their own. From that minute everyone plans by how
  fast the roads really are: they go round if that is quicker, leave earlier for work, clubs and meet-ups if the scenario has people
  leave in time, and choose between bus and walking by it. Nobody plans for a slowdown that has not begun, or for the end of one.
- **Journeys under way.** A car or bus takes up the new pace at once, wherever it is on its stretch of road, and from the next
  junction goes round if that is quicker. When the slowdown ends it speeds up in the same way. What happens behind it makes no difference.
- **Buses.** A line that goes there and back can take longer one way than the other. Buses may be bunched for a while afterwards.
- **Parking.** Drivers still make for the nearest space to where they are going, however slow the road to it is.

**Who asked for it.** Every slowdown and every closure belongs to the scenario, a government or a director (`Source/RoadOrders.h`). A road opens only
when everybody who closed it has opened it again, and nobody can lift another's slowdown. So far only scenarios give such orders. Places that a government
shuts have no owners yet.

This is not traffic. Cars do not hold one another up, there are no queues, and a slow road is no more crowded than any other. A driver who can park at
the door does not think of walking instead, even where the road is so slow (less than about a fifth of the usual speed) that it would be quicker. One who would have to walk
from where they park weighs the two up, as they always have.

The program prints how many cars went another way during a journey and how many bus lines began to. Measured on 27 December 2026:

- **With none planned** nothing changes: 72 runs of four days of 24 versions of the market town, with and without roads, cars, buses at real speeds,
  a government and closed roads, had everybody in the same place every minute as before, and so did a town of 10,000.
- **Nothing gets lost.** Four runs of nine days of a small town with 60 slowdowns in each, two of them with 15 closures as well, lost no car, left nobody stuck and
  had every bus running at the end.
- **Running time.** In a town of 10,000 with a street every four squares, three runs of three days with two slowdowns a day took no longer than chance
  would explain, and with 25 a day about a fifth longer. With none it costs nothing that could be measured.

What slow roads do to the disease has not been measured, and nothing has been fitted again.

## Hospital beds

A hospital has `beds`, for patients only. Staff always get in, however full it is, and take up none of them. With every
bed in the town taken, someone who needs one stays at home, and is more likely to die. They are counted once for each
illness, in `no hospital bed.csv`. The government's figure for beds in use goes by the same beds.

A hospital placed in the editor has as many beds as its capacity until somebody says otherwise (`change x y beds=N`). One
from a file made before there were beds, or with `beds=0`, works as it always did: patients and staff share the capacity,
and a full one turns its own staff away. The program says so when it opens one.

## How long people stay

Someone who goes out has in mind how long to stay, drawn lopsidedly: most visits are around the usual length for that
kind of place and a few run on all evening. They do not watch the clock. Every ten minutes or so they think about it
again, and may go home early - because what drew them out has been seen to, because the weather has turned, because
they feel ill, because the place is packed or deserted, or because there is work in the morning. At the time they
meant to leave they may put it off, up to three times. The long tail this produces matters: a few very long visits
carry much of the risk of going out at all, and shortening opening hours cuts that tail in a way that a fixed visit
length cannot show.

## Government

A town has no government unless its scenario gives it one (`set government rules`), and without one nothing below
happens and not one random number is drawn. With one, every figure is an assumption that has been fitted to nothing;
they are listed with their reasons in `Shared/GovernmentSettings.h`, and each is a setting that starts `government.`

**Who decides** is kept apart from **what follows**. A `Government` is told once a day how things stand and answers with
what is ordered; `Governance` carries it out, whoever ordered it. What it is told is only what a real one would know:
the cases reported in the last two weeks, which are 40% of those there were, three days late, along with the beds in
use, the deaths, the equipment in store and the share of people vaccinated. A trained network can take the place of the
rules by answering the same question, and `Tools/governments` runs any number of them on the same town and seeds. What
the government itself draws at random, whose case is found and who is a key worker, comes from a generator of its own,
so one that orders nothing leaves a run exactly as it would have been.

**The rules** have three levels. Each comes in the day the reported cases of the last week reach a share of the town
(0.1%, 0.3% and 0.6%) or the hospital fills so far (10%, 25% and 50% of beds), and is eased one level at a time once the
figures have been below what it needs for a fortnight. A small town also needs at least three, six and nine cases, as
otherwise a level would turn on one person's test.

| Level | What comes in with it |
| --- | --- |
| 1 | Masks in shops, on transport and in other indoor places where people are not eating or at a desk; equipment for hospital staff |
| 2 | Pubs, clubs, cafes, restaurants, cinemas, theatres and arenas shut; no visits to other households and no clubs |
| 3 | Shops and places of worship shut, but not supermarkets; schools shut; offices for key workers only (30%); everyone else to stay at home but for one trip a day, for food or to walk in the open |

A place that is shut is shut to everyone, and its pupils and staff stay at home. The rest is up to people. The share who
do as they are told (80%) are the most careful and conscientious ones, not a random draw, and the same order decides who
accepts a vaccine (85%). With approval on, who they are can change from day to day: see Approval. A visit takes two: nobody calls on a friend who is keeping to a ban on mixing, whatever they
think of it themselves. The same goes for meeting up with friends and for lifts between households. Nobody wears a mask in
a car, where it was advice and not law. People sent home from work have the day to themselves, and until they are told to stay at home
they go out in it.

**A mask** stops half of what its wearer gives off and three tenths of what they would breathe in. People under eleven
do without.

**Hospital equipment** stops four fifths of both. It is not something hospitals simply have: it is worn only while the
government says so, by staff on the ward, one set for each shift. There are five sets in store for each of the staff,
about a week's worth, and seven days after it is first declared half a set a day for each of them starts to arrive, which
is less than the 0.7 or so they get through. When the store is empty the staff who come on shift go without. Before it is
declared, and in a town with no government, the hospital is as dangerous as it ever was. Staff who fall badly ill on
shift are admitted like anyone else, and are back on the staff when they are over it.

**A vaccine** exists from day 300, longer than most runs, so a scenario that wants one sets `government.vaccine_ready`.
There are doses for 0.5% of people a day, hospital staff first and then from the oldest down to twelve. Two weeks after
their dose a person is 60% less likely to catch the disease each time they meet it, and if they do is 80% less likely to
need a bed or die.

Left out: people tiring of the rules (except through approval), a vaccine wearing off or needing a second dose, tracing
contacts, ordering the ill to isolate (the careful do so already), schools staying open for key workers' children, help
for those who lose their work, and (except through fear, see Approval) any difference in how seriously people take the
disease as it spreads.

**What it does.** `governments market-town.cvsn 12 30 30`: the market town of 600 people, 30 days, 30 people ill at the
start, the average of twelve runs of each on the same twelve seeds. Each measure on its own is in force from the first
day to the last. Measured on 26 December 2026, before cars and friends asking friends along were merged; run it again
after that.

| Government | Ever ill | Change from none, with its standard error | Most in hospital at once |
| --- | --- | --- | --- |
| None | 271 | | 6.0 |
| **The rules** | 68 | -203 ± 18 | 3.7 |
| Schools shut | 102 | -169 ± 17 | 2.8 |
| Masks | 192 | -80 ± 16 | 4.3 |
| Hospital equipment | 229 | -42 ± 16 | 5.0 |
| Hospital equipment that never runs out | 227 | -45 ± 16 | 5.2 |
| Offices for key workers only | 252 | -20 ± 13 | 5.7 |
| Stay at home | 258 | -13 ± 20 | 5.7 |
| No mixing | 262 | -9 ± 16 | 5.8 |
| Hospitality shut | 263 | -8 ± 17 | 6.1 |
| Shops shut | 264 | -8 ± 11 | 5.3 |
| All of the above | 48 | -223 ± 21 | 2.0 |
| Vaccine from day 0, at 0.5% of people a day | 260 | -12 ± 5 | 5.7 |
| Everyone willing vaccinated beforehand | 126 | -146 ± 21 | 2.0 |

How to read it:

- Runs on one seed are the same epidemic only until a government first changes what somebody does; after that they part
  company like any two runs. A change of less than about two standard errors is no evidence of anything. That covers
  offices, staying at home, mixing, hospitality and shops, each on its own, and they are in no order among themselves.
- The rules spent 27 of the 30 days at some level and 22 at level 3. With 30 people ill among 600 at the start they are
  soon at the top, so this shows what a lockdown does and not how well the lower levels do.
- Shutting schools does most of the work because about half of all infections in this town happen in them, and shutting
  venues does little because they have only about one in twenty-five. That is as much a fault of the model as a
  finding: schools and hospitals come out above the believable range given above and venues well below it, so the order
  of these measures should not be read as advice about a real town.
- Equipment cut infections in the hospital from 43 to 13, and to 3 when it never ran out. The total was no different
  between those two, as far as twelve runs can tell.
- Deaths were one or two a run, too few to compare.

The levels are set by shares of the town and of its beds. In a town of a few thousand or more the least number of cases
stops mattering, but one made bigger by raising `people` alone still has one hospital, and a few patients will trip
`beds_for_level`.

## Approval

Off unless a scenario asks (`set approval on`). With it on, every strength and `approval.mix` are 0 until set, but
`approval.fear_absent` and `approval.fear_mask` are not (see below): set those to 0 as well and a run is exactly the same as
without. Nothing is taken
from the run's random draws for it. `approval.csv` has a line a day.

Each person's approval is the plain average of five parts from 0 to 1. Each part starts at the person's usual level (0.3
to 0.7, by keyed luck and nothing about who they are), goes 5% of the way back to it every day, and is moved at midnight
by the day that has just ended:

| Part | Falls | Rises |
| --- | --- | --- |
| Trust | when an order is reversed within a fortnight of its last change; with no hospital bed for them, their household or a friend, or for others in the town (both 0 for now) | slowly, once orders have not changed for a fortnight |
| Worry | | when more people are visibly ill than a week ago, when cases are reported, and while someone they live with or know is ill |
| Patience | while a ban on mixing or an order to stay at home is in force, kept to or not, or their work or school is shut to them | |
| Money | when the pub, shop or the like where someone in the household works is shut by order; offices and schools go on paying | when furlough (`money.furlough`, 0 unless set) covers it |
| Fairness | when they have lost more days of work or school lately than others have | |

Those who disapprove mind losses more and are won over less: a loss counts 1.5 less their approval, and a gain 0.5 more
than it. A scenario is refused if the way back is too weak to stop that carrying people to one end or the other.

**Fear** is kept apart from approval. The same things raise it as raise worry, and it does not matter what the person
thinks of the government. A town with no government has fear too, from what people see, but nobody there is blamed.

**Who keeps to each rule** is worked out from both at midnight, for masks, for not mixing, for staying at home and for taking the vaccine.
`approval.by_approval` and `approval.by_worry` say how much each matters and `approval.mix` how far different rules are
kept to by different people. All are 0, which gives the same people as `government.compliance` does for the three rules,
and as `government.vaccine_uptake` does for the vaccine. At `mix` 0 there is one
list of people, at 1 a separate one for each rule, and the number who follow at usual approval never changes.

**The vaccine.** Everyone of twelve and over is in line, in the usual order, and is asked once, when there is a dose for
them. Someone ill keeps their place and is asked when they are over it. Whoever says no is never asked again, even if they
change their mind, and their dose goes to the next in line: asking only once is an assumption. `approval.mix` does not touch
the vaccine, and at strengths of 0 the same people have it on the same day as without approval. `vaccine` in `approval.csv`
is the share of the living, children included, who would say yes if asked that day. It is not the share vaccinated: that
is in the `vaccinated` file.

**Fear also acts by itself.** With `approval.by_worry` above 0 the most careful of the frightened stay in, going out once
a day for food or air, or keep apart from other households, with no order and with or without a government. An order
never frees them. Keeping in like this does not stop them going to work or school.

**Fear can put a mask on**, with or without a government. Each midnight the chance for each person is `approval.fear_mask`
times their fear: 0.3, so at most three in ten. Whoever it falls on wears one that day, where one would be ordered and to the
same effect (see Government). People under eleven and patients do not. An order to wear masks adds to this and never takes
it away. It is drawn afresh each day. `approval.csv` counts those it fell on who were not already keeping to an order, whether
or not they went anywhere that day where a mask is worn. The figure has no source.

**Fear can keep someone off work or school**, whether or not there is a government. Each shift or school day, the chance is
`approval.fear_absent` times their fear: 0.005, so at most one in two hundred. It is settled once, as they are due, and they
stay at home for those hours. Staff of pubs, shops and the like lose the day's pay, with no furlough; others are paid.
`approval.csv` counts them. The figure has no source.

**The government hears** of approval by a weekly poll: its `public_anger` is 1 less the average approval of the living, asked
every seventh day from the first and heard a week later. Until the first is in, on day 7, and always with approval off, it
is 0, which there means nothing is known and not that nobody is angry. No rule uses it yet.

**None of these figures comes from data.** They are guesses, in `Shared/ApprovalSettings.h`, to be varied. The model can
say what would follow if approval mattered this much. It cannot say how much it matters.

What the settings do on their own: with orders that never change, trust settles a tenth above usual, and so approval
about 0.02 above.

## Household money

Off unless a scenario asks (`set money.budgets on`), and then a run without it is as it always was. Every amount is a
guess and a setting, `money.something`, in `Shared/ApprovalSettings.h`. The unit is one day's pay for an average job. All
luck is looked up, so nothing is taken from the run's random draws.

**Each midnight**, for the day that ended, each home has its pay come in, pays its needs (rent, food and bills), and then
spends on what it wants, keeping the rest. Below `money.cushion` days of needs in hand, wants are cut. A home with no pay
for `money.benefit_after` days is given `money.benefit` of its needs. Pay depends on the kind of place. A day is unpaid,
for the first reason that applies, if the place was shut by order (`money.furlough` of it is paid), fear or crime kept
them from a pub or shop, they were held or in prison, or they were off ill (`money.sick_pay` of it is paid). Nobody held
or in prison can work from home, so theirs is lost even where the workplace is damaged or its staff are sent home.
Savings at the start average `money.savings` days of needs, spread by `money.savings_spread`.

**Two feelings**, each from 0 to 1, which take about `money.sinks_in` days to follow the facts. *Desperation* is the share
of needs going unpaid. *Disgruntlement* is the share of wants gone without beyond what the home went without to begin
with, and is never less than desperation: nobody goes without needs and does not mind.

**What they do:**
- Approval's money part falls with disgruntlement, in place of the day's lost pay. Thanks for furlough stay.
- The push to theft is desperation, with `crime.by_hardship` setting its strength as before. `crime.hardship_at`,
  `money.hardship_fades` and `prison.pay_after` are not used.
- The disgruntled go out less: each outing to a shopping centre, cafe, restaurant, pub, nightclub, arena, cinema or
  theatre, including a club or meeting friends there, is dropped with a chance of `money.cut_back` times their
  disgruntlement. Supermarkets, shops, parks, places of worship and friends' homes are not affected.
- People find work. A job that a sentence costs someone comes free. Each midnight those without work who are 18 to 64, or
  who lost a job in the run, each have a `money.job_found` chance of the job that has been free longest, with its hours
  and days off. Students, the dead, those held, sentenced or in hospital and former guards do not look, and a guard's seat
  stays empty. There are never more jobs than the town began with.

**Pensions.** With `money.pension` above 0, each midnight every living person of 65 or over with no job brings in that
share of their own needs: what they need themselves and their part of the rent, which is split evenly between the
grown-ups at home. Those in prison, or waiting to go, are not paid. A pension is not pay, so the benefit still looks at
how long a home has had none, and then makes up only what the pension falls short of. The money comes from nowhere: there
is no tax. It is off, at 0, unless a town asks.

**Benefits.** With `benefits.on`, the single benefit above is not paid, and those under "Benefits" below are.

`money.csv` has a line a day. "Outings cut" counts the times someone thought better of going, and "pension", the last
column, is what was paid in pensions.

**What it leaves out:** nobody owes anything, there is no tax, and stolen money helps nobody. People inside still count in
their home's food bill. Everyone over 65 who has a job goes on working. Guards are paid by the week they began with,
whatever their rota does. Someone newly hired at a hospital does not change the number of hospital staff that protective
equipment is counted by, or the order of vaccination.

## Benefits

Off unless a scenario asks (`set benefits.on on`), and they count only with household budgets. With them off every file is
as it was. They take the place of `money.benefit`, and each can be switched off alone: `benefits.low_pay`,
`benefits.child`, `benefits.lost_job` and `benefits.pension_top_up`.

**The unit** is an average day's pay after tax, which is taken to be 130.35 pounds: the full-time median of April 2026,
811.20 pounds a week [3], less income tax [4] and National Insurance [5], over 5 days. The model has no tax, so its pay is
take-home pay. Every rate is for a calendar day. The sources were read by whoever planned this and not checked again when
it was built.

| Setting (`benefits.` and) | Usual value | Real figure it comes from |
|---|---|---|
| `single`, `couple` | 0.107, 0.168 | Universal credit, 25 and over: 424.90 and 666.97 pounds a month [6] |
| `further_adult` | 0.107 | **Guess**: as much as someone alone |
| `per_child` | 0.077 | 303.94 pounds a month [6], for every child since April 2026 [7] |
| `rent_share` | 1 | **Guess**: rent is paid in full. Real help is often capped |
| `work_allowance` | 0.108 | 427 pounds a month, for homes with children [8] |
| `taper` | 0.55 | 55p in the pound [8] |
| `savings_from`, `savings_to` | 46, 123 | 6,000 and 16,000 pounds [6] |
| `savings_count` | 0.00057 | 4.35 pounds a month for each 250 pounds over [6] |
| `averaged_over` | 30 days | **Guess**, standing for monthly assessment |
| `claimed_by` | 1 | **Guess**: every home claims what it can |
| `first_child`, `next_child` | 0.030, 0.020 | Child benefit, 27.05 and 17.90 pounds a week [9]; the page gives no tax year |
| `claw_from`, `claw_to` | 1.013, 1.351 | 60,000 and 80,000 pounds a year [10]. These are before tax, and are kept as they are |
| `lost_job_pay`, `lost_job_days` | 0.105, 182 | 95.55 pounds a week for 182 days [11] |
| `old_single`, `old_couple` | 0.261, 0.398 | Pension credit and the like, 238.00 and 363.25 pounds a week [6] |

**Each midnight** each home's benefits are worked out from the facts of that day. The dead, and whoever is in prison or
waiting to go, are left out of the claim, though those inside still count in the home's food bill.
- **Low pay**, as universal credit, for a home with anyone of 18 to 64, in work or not: the allowance for its grown-ups of
  that age, plus `per_child` for each child, plus `rent_share` of the rent times the share of its grown-ups who are under
  65; less `taper` of the pay above the work allowance (which only a home with children has), less any lost job pay, less
  `savings_count` of the savings above `savings_from`. Never below nothing, and nothing with savings above `savings_to`.
- **Child benefit** for every home with children: `first_child`, and `next_child` for each further one. It shrinks evenly to
  nothing as the best paid's daily pay goes from `claw_from` to `claw_to`. On the wages as they are **it is taken from
  nobody**: the best paid earn 1.2 for a day worked, about 0.86 averaged over the week.
- **Lost job pay** for whoever lost a job during the run, is 18 to 64 and still without one, for up to `lost_job_days`.
- **Pension top-up** for a home with nobody under 65: up to `old_single`, or `old_couple` for two or more, plus the rent,
  less its pensions and pay. In the town of 10,000 it is paid to about 700 homes, about 70 a day in all, because a pension
  of 1.1 times a pensioner's own needs, 0.462 for someone alone, is below 0.261 plus a rent of 0.3.

Pay means wages, sick pay and furlough, and both low pay and child benefit go by its average over `averaged_over` days.
Judged day by day every worker would look jobless on a day off. The average starts at each home's usual pay, so after a job
is lost the help builds over about a month, much as a real first payment takes about 5 weeks [12]. Whether a home claims is
drawn once, by looked-up luck, and holds for every benefit. What a home gets on the first day is part of what it is used to.

**Governments.** A government's orders say of each benefit what its full rate, before anything is taken off, is multiplied
by and what is added to it, and it is told what benefits cost on the day that ended. A change is first paid at the next
midnight, and does not count as a change of orders for trust. The rules change them only by lockdown level:
`government.low_pay_at` (1 to 3, or 0 for never) and `government.low_pay_extra`, and the same for `child`, `lost_job` and
`pension_top_up`. `low_pay_extra` is 0.022, the 20 pounds a week added in the pandemic [13]. The other three extras are 0,
so give them a figure as well as a level. A government cannot switch on a benefit that the scenario has off.

`benefits.csv`, written only with benefits on, has a line a day: what each came to and how many homes had it, and the
child benefit that high pay took off. The total is in the `benefit` column of `money.csv` as before.

**What it shows, and what it does not.** It shows that the town can be solvent, not that real poverty is as low as it is
here. The allowance (0.107) happens to nearly match the need chosen for the town (0.12), and the rent is paid whatever it
is, so passing is partly built in. In a trial with only 80 in 100 of the rent paid, 3 to 4 homes in 100 were desperate
after 60 days and 5.1 after a year. The money comes from nowhere until there is tax. Nobody is worse off for not working,
because looking for work takes no account of money. A real couple of mixed age makes one claim, not the split one here.
Left out: disability, the benefit cap, rates for those under 25, help with council tax, and sanctions.

**Sources.**
[1] [Universal Credit statistics, August 2026](https://www.gov.uk/government/statistics/universal-credit-statistics-29-april-2013-to-13-august-2026/universal-credit-quarterly-statistics-29-april-2013-to-13-august-2026) ·
[2] [Households, ONS 2025](https://www.ons.gov.uk/peoplepopulationandcommunity/birthsdeathsandmarriages/families/bulletins/familiesandhouseholds/2025) ·
[3] [Earnings, ONS 2026](https://www.ons.gov.uk/employmentandlabourmarket/peopleinwork/earningsandworkinghours/bulletins/annualsurveyofhoursandearnings/2026) ·
[4] [Income tax](https://www.gov.uk/income-tax-rates) ·
[5] [National Insurance](https://www.gov.uk/government/publications/rates-and-allowances-national-insurance-contributions/rates-and-allowances-national-insurance-contributions) ·
[6] [Benefit rates 2026-27](https://www.gov.uk/government/publications/benefit-and-pension-rates-2026-to-2027/proposed-benefit-and-pension-rates-2026-to-2027) ·
[7] [Citizens Advice](https://www.citizensadvice.org.uk/benefits/universal-credit/claiming/check-how-universal-credit-is-changing-in-2026/) ·
[8] [Wages and universal credit](https://www.gov.uk/universal-credit/how-your-wages-affect-your-payments) ·
[9] [Child Benefit](https://www.gov.uk/child-benefit/what-youll-get) ·
[10] [High income charge](https://www.gov.uk/child-benefit-tax-charge) ·
[11] [New Style JSA](https://www.gov.uk/jobseekers-allowance/what-youll-get) ·
[12] [First payment](https://www.gov.uk/universal-credit/how-youre-paid) ·
[13] [The 20 pound uplift, 2021 regulations](https://legislation.gov.uk/uksi/2021/313/pdfs/uksiem_20210313_en.pdf).
Sources 1 and 2 are for comparison: 7.2 million households on universal credit, about a quarter of all, at an average of
1,090 pounds a month. In the town of 10,000 low pay help goes to about a third of homes, at about 1,000 pounds a month.

## Crime

With `crime.offences` on, offences happen and are counted. With only that on, **nothing in the town changes:** nobody is
hurt, loses anything, breaks a rule in effect or shuts anything, and a run with crime on is the same run as one with it
off. The luck is looked up (`Keyed.h`) and `Crime` can only look at the town. What offences do is under "Harm" below.

**Who.** Each adult may mean to commit one offence a day: rule-breaking, burglary, shoplifting, theft from the person, car
theft, assault, criminal damage or public disorder. What each is like is drawn once from the seed, never from age or home.
There is a chance they would have in any case, very uneven between people, and on top of it a push from low approval
(rule-breaking, damage, disorder), from lost pay (the four thefts) or from having seen a friend at it (rule-breaking,
disorder). Nothing pushes anyone to assault. All three pushes are 0 unless a scenario asks. Because of lost pay, a town with
crime on counts it (see "Approval") whether or not approval is on.

**Whether it happens.** From a time of day drawn for them they wait for the first minute in the right setting, and try
once. Burglary, damage: away from home, within 800 m. Shoplifting: in a shop that is serving. Theft and assault: with
someone, in the same place or near them out of doors. Car theft: out of doors, a parked, empty car of another household.
Disorder: ten grown-ups together, not at home, an office, a school or a hospital. Rule-breaking: a rule in force that they
otherwise keep to. Nobody offends while dead, asleep, at work, in a car or in hospital; midnight ends the day's intention.
The target is chosen first, and only then whether to go ahead: someone in puts off a burglar, people about put off a car
thief, staff a shoplifter. Victims of theft and assault are adults. Attempts that come to nothing are kept, and not counted.

**Who knows.** Grown-ups who are there and awake may see it, and a friend or someone of the same household is recognised.
It is **discovered** at once if anyone saw, and theft and assault as soon as the victim is awake. Otherwise a home waits for
a grown-up of the household to be in and awake, a car for one to be where it stood, and damage to a workplace for staff.
Shoplifting is found only if seen or noticed by staff, and disorder, rule-breaking and damage to open spaces, empty houses
and places with no staff only if seen. Then one draw says whether it is **reported** and one whether police **record** it.
With no government and no police (see "Police") there is nobody to tell, and the record says "not recorded", not 0.

**What is written.** `crime.csv` has each offence by day, `crime true.csv` everything that happened, and
`crime recorded.csv` only what the police know, which never says who did it unless somebody who knew them saw.
Rule-breaking is never added to crime.

**Base rates** are placeholders. `crime_rates` works out what they would have to be for recorded crime to meet a target in
a reference run with nothing restricted and nobody ill, without waiting for rare things to happen. No targets have been
chosen or checked. The true level behind a recorded one depends on the noticing and reporting chances, which have no
checked source.

**Harm.** Three switches, all off, each doing nothing unless offences happen and each working without the others.
`Crime` still only looks; it leaves a short list of news each minute, and `Harm` reads it and is the only thing that
changes the town. Who is hurt and for how long comes from looked-up luck, so how much is reported changes none of it.

- `crime.breaches`: whoever breaks a rule ignores it until midnight, and so can catch and pass on infection. Where staying
  at home and no mixing are both ordered, breaking the first breaks the second too. Fear still keeps the frightened in.
  Infections are counted as caught during a breach if the one who caught it, or someone infectious who was with them, was
  in breach. That does not say the breach caused it.
- `crime.effects`, at once: an assault may injure, a burglary with a grown-up awake in may hurt one of them, and a fire
  may hurt those inside. The hurt are off work and at home, or in a hospital bed; they are not patients of the epidemic,
  though one who falls ill keeps the bed. A stolen car is gone for some days and a burnt one for good. A burnt pub, shop,
  office or school shuts to everyone until mended; homes, hospitals, stations and open spaces do not. A home just burgled
  can be made to draw the next burglar (`crime.again`, 0 unless asked).
- `crime.effects`, when found out: money is lost (never for a car taken, only one damaged); victims, the hurt and their
  households trust the government a little less; and a friend known to have done it is less of a friend. A friendship mends
  day by day unless nothing is left of it. Pay is lost on days that crime kept someone from a pub or shop; offices work
  from home, and government jobs, such as in schools and hospitals, go on paying. What crime costs counts as hardship but
  not as lost pay in approval, so it is not felt there twice. With household budgets it comes out of savings, so it can
  reach approval as money if it leaves a home short.
- `crime.wariness`: victims of theft and assault make about half their optional trips for up to two weeks.

`crime harm.csv` has these by day. Hardly any of the sizes has a source. The base rates have not been solved again with
harm on, since pretending does no harm.

**The figures** are in `Shared/CrimeSettings.h`, each marked as a guess, as unchecked or as ruled. Reporting shares are
from the England and Wales crime survey of 2009/10 and have not been checked against it. They are all to be varied.

## Police

With `crime.offences` and `crime.police` on, recorded crime becomes police cases. Police need a police station on the map
(`place police X Y`); with none, nothing is recorded, government or not. With one, crime is recorded even with no
government. A station has 2 officers and 2 cells unless said, is always open and is never shut or burnt. It takes its
officers from other jobs whether police are on or not.

Two officers work different shifts and take different days off, so they cover 80 of the week's 168 hours, some on every
day, and none from midnight to eight.

**Other places** open all week share their staff between shifts, and each has two days off. With no more than two to a
shift their days off are staggered; with more, they go by each person's turn on the shift. With two or more staff somebody
is in every day, though not necessarily on every shift (with exactly two to a shift, every shift is covered). A single
worker leaves two days bare. Offices and schools shut at the weekend.

**A case.** Each recorded offence but rule-breaking is one. An officer on duty in the station takes one case at a time.
There are two kinds of job: screening, the oldest case that nobody has looked at; and casework (arrests among it), taken
by the offences that come first (`crime.police_first`, violence unless said), then a named suspect, then the oldest.

**Time kept for casework.** `crime.casework_time` (0 to 1, a third unless said: a guess) is the share of officers' time on
cases that goes to casework when both kinds are waiting. Without it, police with more new cases than they can screen
investigate nothing and arrest nobody, which is what 0 does: screening always comes first. Each officer keeps their own
count, so one alone still gets the share: casework is next if they have done no more than their share of it. A job is
finished before the next is chosen, so the share shows over days. A job chosen while only one kind was waiting is not
counted, so time that one kind cannot use goes to the other and is not owed back. Time seeing to breaches is outside it.

A job takes its minutes divided by the level
(`crime.police_level`, the share of duty time spent on crime), and is kept when a shift ends.

1. Screening. Where nobody saw the offender there is one small chance of finding a suspect; otherwise the case closes.
2. Casework. As it begins the victim may drop it, never for arson or where there is no victim. At its end a suspect is
   named if there is one already or if one can be found.
3. Arrest. An officer takes the case when the suspect is indoors, not at work, not in anything that moves, a bus stop or a
   hospital, not waiting for a lift and not needing a bed. The suspect is put straight into the nearest station with a free
   cell; the officer's journey is not drawn. That takes `crime.arrest_minutes`. A case with no arrest yet waits.

**While held**, from `crime.held_from` to `crime.held_to` hours and never over 24, someone works, visits, meets and offends
nowhere, forgets what they had arranged, and loses a day's pay for each shift that begins, whatever the job. Someone who
falls badly ill is let out at once.

**What becomes of them** is one draw when the holding ends, and settles every open case with that suspect. A share
`crime.punished` are fined `crime.fine` days' pay or given a prison result, the rest let go. Prison, `crime.prison` of all
holdings, is only for burglary, arson, an assault that injured (which needs `crime.effects`) or someone fined or given
prison before. With a prison they are then sent to it (see "Prison"); with `prison.on` off, a prison result is written
down and the person let go.

**Rule fines** (`crime.rule_fines`, with a government and `crime.breaches`). A breach that begins away from home may be
noticed by an officer with nothing to do, and is never queued. A warning changes nothing; a fine costs `crime.rule_fine`
days' pay, makes the person feel less fairly treated, and has them keep the rules again at once.

**Deterrence** (`crime.deterrence`, 0 unless asked) takes off the part of offending that comes from being pushed to it,
never what people would do anyway, by
`1 - min(1, deterrence x (level x officer hours a week / residents) / (0.5 x 80 / 600))`.
**Reporting** can fall with approval (`crime.reports_by_approval`, 0 unless asked): the victim's, or the household's
grown-ups', or the town's.

A case that no officer has touched for `crime.case_days` closes. With no government the level is 0.5, violence comes
first and there are no rule fines, whatever the scenario says.

The police never see who really did anything. All they learn is what is written down and the answers to two questions,
whether the victim drops it and who did it, and the luck of each goes by where it was, who the victim was and when it was
reported, so changing an unknown offender changes nothing that the police have.

**A higher level looks free** only because the rest of an officer's day is not modelled. Say so beside any result that
compares levels.

`police.csv` has each day and `police cases.csv` each case. Neither is from the true list.
"Days waiting" is 1 on a day when some case that could be worked had no officer; "hours held with no officer" adds up each person's. The base rates have not been solved again with
police, and are to be later. The one scenario file that turns police on, `Scenarios/market-town-prison.txt`, is
untuned for that reason. "Police capacity never bound"
at the end of a run means that no case ever waited for an officer who was on duty and busy. Hardly any of these numbers
has a source.

**Infection.** Officers and those held share one room. Its figure for places outside the home is `crime.station_spread`,
1 unless said, in place of the disease's usual 28: try both.

## Known limits of crime and police

- Every rate and size is a placeholder, a guess or unchecked, and none has been tuned.
- One check, that theft pushed by lost pay levels off over a long run instead of running away, narrowly failed. It was run
  before household budgets, so it speaks only of a town without them. With budgets, a test shows that desperation levels off
  when people can find work again, but it has no theft in it, and no check of theft in a whole town is on record.
- What fines do to the amount of theft is not clear.
- There are no riots. There is no money beyond pay lost and what crime and fines cost.
- GitHub builds and tests the model on Windows with CMake, and the tests pass there. `CovidSim.vcxproj` is out of date and
  leaves out most of the newer source files, so build with CMake.

## Prison

A town with offences and police has a prison unless `prison.on` is off. It is off the map, at the first police station,
and people go in and out through a station.

**Too strong a link to the town.** Real prisons hold about 0.8 people for a town of 600 (139 per 100,000, England and
Wales, October 2026, World Prison Brief). This one holds 20 for every full 600, about 24 times as many, with guards to
match. So the prison is far more able to carry infection into and out of a town than a real one is. Show every result
beside the same run with `prison.on` off, and treat the two real figures as a comparison, not a target.

**Who is there.** 20 places for every full 600 people (`prison.places`). Permanent outsiders fill 16
(`prison.outsiders`): they are not townspeople, are in none of the town's counts and never leave but for hospital. A
dead one is not replaced, and the place stays empty. Five townspeople from the offices guard it (`prison.staff`), taking
8-hour turns. They set off when their shift starts, so a change of guard leaves a gap unless
`travel.leave_early_for_work` is on. The gaps are counted, and nothing inside depends on a guard. With nobody sentenced
and no guards, a run is exactly the run with no prison.

**Sentences.** The days really served are `prison.sentence`, by offence, with `prison.sentence_arson` and
`prison.sentence_injury`. Days inside are those divided by `prison.speed` (10), and at least `prison.shortest` (2). The
longest of the offences settled together counts, from the minute of sentence. Burglary, shoplifting, arson and injury are
from sources read only in summary; the rest are guesses, 7 days inside for criminal damage and for a repeat assault with
nobody hurt among them.

**Inside**, someone eats, sleeps and breathes. They do not work, visit, meet, make friends or offend. Then they are let
out at the station they went in by, and make their own way, ill or not.

**A full prison.** With no place free, someone sentenced waits in the station cell, and the wait counts. If the police
need that cell and have no other, the townsperson in prison with the least time left goes home early. Outsiders are never
moved out to make room.

**Hospital.** Anyone inside who needs a bed goes to the nearest hospital with one free and staff in, and comes back when
better. With none, they stay where they are held. The sentence runs on, and one that ends in hospital leaves them there
as any other patient. Outsiders take real beds, though the government does not count them as in hospital.

**Job and money.** With the chance `prison.job_lost` (0.67), drawn once and whatever the length, someone with a job loses
it. Without household budgets it is gone for the rest of the run, as the model then does no hiring; with them, see
"Household money". A day's pay is lost at each shift they would have worked while
inside, and, for a lost job, after release too unless `prison.pay_after` is 0. Lost pay fades 2% a day, but a home with
one earner is still at the strongest push to theft after about 16 days and stays there, so be careful with theft
figures. A kept job is gone back to. A home with a child and no grown-up left is counted, and nobody is sent to look
after them.

**Cells.** Outsiders fill the first bunks, and someone sentenced takes the lowest free one after them, keeps it while in
hospital and gives it up on release. What spreads inside is scaled by `prison.spread`, 1 unless said, in place of the
disease's usual 28.

Each prisoner has a fixed cell, `prison.cell` of them to each (2 unless said). The bunks are dealt round the cells in
turn, so no draw is needed and the spare bunks are beside different people. Each minute a susceptible prisoner's chance
of catching it, times how readily they take it in, is

`IN_CELL x mate x cellmates + other x ((1 - IN_CELL) x all prisoners + guards)`

where the last three are what the infectious among them give off, `mate` is the air of a room of one cell and `other`
is the air that the guards breathe. With two to a cell, a cellmate counts about ten times as much as anyone else, minute
for minute. A cell is never counted as bigger than the prison. Guards breathe as staff do anywhere.

Guesses, none with a source (none was looked for): `IN_CELL` is 2/3, 16 hours of 24; cells are fixed and nobody is moved;
no air passes between cells; two to a cell; and the air of a hospital ward.

**Less now spreads inside** than when everyone was treated as a cellmate all day, about half as much in a trial.
`prison.spread` can raise it. It has not been tuned to the old level.

`prison.csv` has each day and `prison sentences.csv` each sentence. "Turned away" counts prisoners who needed a bed and
found none; "turned away while an outsider had a bed" counts anyone in the town.

## The base town

`Scenarios/base-town.txt` is one English town of 10,000, meant for business economics and for calibration to stand on.
`Scenarios/make_town.py` writes it, and the file is never edited by hand:

```
cd Scenarios && python3 make_town.py --people 10000 > base-town.txt
cvsn edit base-town.cvsn < Scenarios/base-town.txt
```

The same arguments give the same bytes on every machine. `--people` takes 2,000 to 100,000, and the number of places
follows it. A town smaller than 10,000 has one of each kind at least, made smaller where less than one is its share.
`--homes-per-square` and `--road-spacing` change the layout. The market town of 600 stays as it was, for quick tests.

| In the town of 10,000 | Number | Staff each | Where the figure comes from |
|---|---|---|---|
| Homes of 1, 2, 3, 4, 5 and 6 people, in 100: 30, 34, 16, 13, 4, 3 | 4,239 | | Census 2021, England and Wales |
| Nurseries, for 95 children | 8 | 15 | Guess; the model sends every under-5 |
| Primary schools, 300 places | 3 | 35 | Average of 272 pupils (DfE, 2024-25); staff guessed |
| Secondary school, 720; sixth form, 320 | 1 each | 80; 40 | Guess: the real average is 1,062, but the town has about 580 pupils |
| Hospital, 24 beds | 1 | 120 | 2.4 beds per 1,000 in the UK (BMA); staff guessed |
| Police station, 6 cells | 1 | 10 | From officers in local policing, England and Wales, 2026 |
| Pubs, cafes, restaurants | 5, 6, 9 | 12, 8, 12 | 5.4, 5.4 and 5.6 per 10,000 (whito.co.uk), extra restaurants standing for takeaways; staff guessed |
| Supermarkets; shops | 2; 45 | 100; 8 | Guess. Retail and wholesale are 15.0% of workers (ONS), a little more than these 560 jobs |
| Cinema; places of worship | 1; 6 | 20; 4 | Guess |
| Parks, playgrounds, sports grounds, nature reserve | 4, 5, 2, 1 | none | Guess |
| Offices, factories, surgeries, care homes (`work`) | 144 | 4 to 120 | What is left of the jobs; the sizes are guessed |
| Bus stops, a station with trains, bus lines | 8, 1, 3 | 2; 4 | Guess |

**Jobs and people.** There are 4,640 jobs: 57.1% of over-16s in English towns of 5,000 to 20,000 work (ONS, Census 2021).
Of grown-ups under 65, 77% want work, and of those 65 and over 12% (about 75% of 16 to 64s work, GOV.UK 2026; about 12%
of over-65s, worked out from ONS 2022). Those of 65 and over without work draw a pension of 1.1 times their own needs
(guess). Children live with their brothers and sisters: of homes with children about 55% have two or more (ONS families,
2025).

**Layout.** 24 homes to a square of 80 metres, about 37 dwellings to the hectare, so that the town is 21 squares, 1.7 km,
across: England's built-up areas hold roughly 36 people to the hectare, a figure worked out from ONS and England's
population as remembered, and so a guess. Buildings stand on squares with a road through them as well as between roads. A
road or street runs every second square each way; with fewer, one car in eleven had nowhere to be kept. Shops, pubs and
the police are in the middle, three clusters of four shops are among the homes, schools and parks are spread about, the
big workplaces are on the west side and the car parks in the centre. 78 households in 100 have a car. All the layout is a
guess. The median journey to work or school is about 1.0 km in a straight line, and one in ten is over 1.55 km.

**Money** is off, as is approval, crime and government: each study turns on its own. What they need is filled in ready: the
prison has 40 places, 14 of them for outsiders, and 15 guards (139 in 100,000 are inside in England and Wales). Rent is
0.3 a day and needs 0.12 for a grown-up and 0.06 for a child, with wants of 0.15, lower than the model's usual values.
These were chosen by the project's owner, so that one wage could pay a home's way, and nobody has measured them. On wages alone
it does not do so for every home: pay comes only for days worked, about five in seven, so a shop or venue wage comes to about half
a unit a day, and two grown-ups with no children already need 0.54. Benefits, below, make up the rest.

**The money check: PASSED, with benefits.** The town has `benefits.on on`, which counts only when a study turns budgets
on. With budgets on and nobody infected, under 5% of homes may be desperate at day 59, the last day counted, and no more
than 1 point above day 30. Money alone, which steps in a second what the whole town takes many minutes over:

| Seed | Desperate, day 30 | Desperate, day 59 | With low pay help off, day 59 |
|---|---|---|---|
| 1 | 0.2% | 0.7% | 12.8% |
| 2 | 0.1% | 0.4% | 11.9% |
| 3 | 0.3% | 0.7% | 12.6% |

Over 10 seeds the average was 0.57% at day 59, 0.88% at day 120 and 0.93% at day 365 (0.66 to 1.13), so it levels off.
Without benefits, on seeds 1 to 3, it was 11.7 to 12.6% at day 59: most of the desperate homes then had nobody in work,
and pay comes only for days worked, so that a shop or venue wage is about half a unit a day where two grown-ups with no
children need 0.54. It is low pay help that mends this; child benefit alone does not. At day 59 low pay help comes to 338
to 358 a day to 1,345 to 1,438 homes and child benefit to 53 to 57 a day to 1,197 to 1,307.
The whole simulator, run for 60 days on seeds 1 to 3, gives the same shares desperate at days 30 and 59.

**What it is not.**
- Nobody commutes in or out: everyone who works, works in the town. Real small towns send many out.
- In the check of a normal week, the one cinema was full at its busiest every day on one seed of three.
- Its one hospital stands for a share of a bigger one that serves several towns. Its beds will run out in a big outbreak.
- `outside_the_home` has not been fitted again for this town. At its usual value the calibrate tool gave an R0 of about
  7 for a trial town of this size, against about 3 for the market town, so **do not use this town for infection results
  until calibration is done**.
- Ages are even within each band, so there are as many people of 95 as of 66, which overstates deaths.
- Friends are picked from the whole town, not the street or the school.
- Nearby homes may see and burgle each other more than in a town with one home to a square, so crime rates need fitting
  again.

## What is deliberately left out

Air flow within a room, droplet sizes, surfaces, wind and which way people are facing. Each would cost work every
minute of every run and none would move the answer as much as the uncertainty already in the figures above.

## Planned (TBC)

None of this is built yet, and details may change.

**The rest of the roads (TBC).** Following roads, closing and reopening them, and slowing them down for a while are done (see "Roads"). Still to come:
people find out about a closure by meeting it, hearing of it or reading the news, and remember it, instead of all knowing at
once; closing only part of a road, or only to some users; adding or removing a road during a run; roads that
fill with traffic. Rivers and railways are crossed only at bridges, and roads can be laid automatically without touching the
ones drawn by hand. Zoning and
pedestrian streets are separate layers that can overlap.

**More public transport (TBC).** Air that depends on the kind of vehicle and its windows, full vehicles that leave people
behind, timetables and sick drivers, fares by zone (buses flat), running costs and parking charges for cars, a choice of how
to travel, and seating.

**Strains (TBC).** Strains mutate inside the town, changing most properties of the virus; the chance of a mutation is set
by the scenario. Each has a short signature showing how close it is to another. Protection after catching it is full for
21 days, then follows points the scenario gives, with straight lines between them.

**Infection from outside (TBC, off by default).** The world outside follows a simple curve that can be adjusted, with any
number of fixed strains competing. It arrives through airports, ports, stations and roads out, and the government sees
it late and under-counted.

**Dashboard (TBC).** A map that can be zoomed, with every person searchable and clickable, and plots of any measure
against time or another. Government actions are listed and marked on the time plots. It uses a new renderer kept in a
repository of its own. The scenario editor moves to it much later; until then whatever it would change keeps a way to be
changed from code.

**Flexible schedules (TBC).** People block out their own day around sleep, work, school and promises, and move hobbies
and rest about. Something coming up makes things just before it less tempting. Pubs cloud judgement the longer they stay.

**Judgement and body stress (TBC).** Drink and illness affect judgement, in lateness and in life choices generally.
Stress, from bad sources and from good ones such as exercise, affects the chance of infection and recovery. How severe
symptoms are comes later.

**Drink, stress and fitness in more detail (TBC).** Alcohol adds to body stress as well as clouding judgement, and
illness clouds it too. Fitness builds over weeks and helps with infection and recovery. Symptom severity is described below.

**Symptom severity (TBC).** Each case is given a severity from 0 to 1, drawn once when the person falls ill, with body
stress shifting the odds. Five levels are read from it: none, mild, moderate, serious and severe. Severe means needing a
bed, and hospital and death totals by age stay as they are now. It is built after body stress and before the refit.

**A much larger town (TBC),** with the disease figures fitted again once everything above is in.

**The rest of crime (TBC).** Crime is counted, does harm, is policed and can end in prison (see "Crime", "Police" and
"Prison"). Still to come: unrest and riots (see "Pushback and riots"). The government will be told of recorded crime only.

**Rules written in a language of their own (TBC).** For rule-based government, whoever builds a scenario writes the
social distancing and lockdown rules themselves and tries them out. The rules would read a great many flags from the
model. A trained network would have access to the same hooks. Which flags to offer is settled once the model is built.

**More for approval (TBC).** Approval itself is built (see "Approval"). Still to come: trust that falls with leaks and
short notice and rises with clear rules; rules that read `public_anger`, which the government already hears; furlough
costing the government money; and money and patience feeding body stress.

**Pushback and riots (TBC).** Low approval that lasts climbs a ladder, district by district: grumbling, quiet
rule-breaking, protests, then riots, usually set off by a spark such as a new rule or a U-turn. Protests are crowds that
can spread the disease. Riots shut damaged places, hurt people, take hospital beds and lower trust further. The rules can
read the level of unrest.

**Difficulty (TBC).** Presets that set the virus and the public separately, so an easy virus can meet an angry town.

| Level | Virus | Public |
|---|---|---|
| Easy | slow, mild | trusting |
| Normal | today's figures | mixed |
| Hard | faster, deadlier | sceptical |
| Nightmare | new variants appear | short fuse |

**Demographics (TBC).** The population varies in social, political, ethnic, religious and economic background, and this
plays into both the public response and infection. It should act through things the model can follow: household size and
generations, crowding, work and whether it can be done from home, money, health, places of worship and gatherings, access
to care and vaccines, and trust in government. Any remaining difference between groups is a setting with a cited source,
off by default. No group is given a tendency to riot or to break rules just for being that group.

Demographics mostly act through behaviour and living conditions, and only indirectly on the chance of infection.

**What the rules language could do (TBC).**

| Kind | Examples |
|---|---|
| Logic | and, or, not, either, unless, at least 2 of, any or all districts |
| Time | for 7 days, within the last 14, since, until, one thing then another, delays, at most twice, not again for 30 days |
| Trends | rising or doubling, averages, forecasts, clamped sliders, weighted scores |
| Government | named states, announcing ahead, a budget, chance of a U-turn, trials in one district |

The budget is what closures cost: each uses some up every day, and when it runs low the government has to reopen unless
there is a crisis. It could refill slowly. Flags are true or false, or sliders such as capacity (0 to 100%) and distance
in metres. There are no free-form loops.

### Example rules (TBC: the language does not exist yet and every name is made up)

Later rules beat earlier ones. No free-form loops. Chance uses the run's seed, so a run can be replayed.

```
# ---------- starting point ----------
defaults:
    state            = calm
    distance         = 0m
    masks            = off
    pubs_open        = true
    pub_capacity     = 100%
    school_capacity  = 100%
    shop_capacity    = 100%
    transport_cap    = 100%
    household_visits = unlimited

budget = 1000                      # spent by closures
costs per day:
    school_capacity < 100%   : 6
    pubs_open == false       : 4
    stay_home == true        : 15

# ---------- what the government watches ----------
define rising:   cases rising 20% a week
define surge:    at least 2 of (cases_per_1000 > 3, rising, positive_tests > 8%)
define crisis:   forecast(beds_used, 14 days) > 85% or deaths within last 7 days > 5
define quiet:    average(cases_per_1000, 7 days) < 1 and not rising

# ---------- moving between states (acts late, on purpose) ----------
when state == calm and surge for 3 days:
    after 2 days: state = alert

when state != lockdown and crisis:
    announce lockdown 3 days ahead         # people may panic buy
    after 3 days: state = lockdown

when state == lockdown and quiet for 14 days and beds_used < 30%:
    state = alert
    not again for 21 days

when state == alert and quiet for 21 days:
    state = calm

# ---------- what each state means ----------
when state == alert:
    distance         = clamp(cases_per_1000 * 0.3m, 1m, 2m)
    masks            = shops, transport
    pub_capacity     = 60%
    shop_capacity    = 70%
    household_visits = 6

when state == lockdown:
    stay_home        = true
    pubs_open        = false
    school_capacity  = 20%                 # key workers' children
    shop_capacity    = 40%
    transport_cap    = 50%
    distance         = 2m
    masks            = everywhere_indoors
    household_visits = 0

# ---------- exceptions ----------
when state == alert and month in June..August:
    pubs_open = outdoors_only

when state == lockdown and days_in_state > 30:
    household_visits = 1                   # support bubble

for people aged 70+:
    when state != calm:
        shopping_hours   = 08:00..09:00
        household_visits = 2 unless state == lockdown

for districts where cases_per_1000 > 8 and state != lockdown:
    pubs_open       = false
    travel_out      = essential_only

for schools where cases_in_school >= 3 within last 7 days:
    close_year_group for 10 days

# ---------- politics, money and patience ----------
when budget < 200 and state == lockdown and not crisis:
    school_capacity = 100%
    shop_capacity   = 70%
    stay_home       = false

when public_anger > 70% for 5 days:
    chance 30%: state = alert              # U-turn, at most 1 time
                                           # otherwise: hold firm

when days_in_state(lockdown) > 60:
    compliance drops 1% per day

when vaccine_ready and doses_available > 0:
    vaccinate in order (health_staff, 80+, 70+, 50+, everyone_12+)
    when vaccinated > 60% and not surge: state = calm
```
