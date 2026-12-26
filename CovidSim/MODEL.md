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
exactly as it did before there were any. A household with a car keeps it outside the house. One person has it at a time,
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

Whoever is waiting for a lift stays where they are, unless the place has shut or they work there and have finished, in
which case they wait outside. A driver who dies or falls badly ill stops where they are and everyone gets out. A car left
somewhere by a driver who is no longer with it is put back outside its house at four in the morning, which stands for
somebody fetching it.

Every figure here is an assumption, those for owning and driving included, and needs checking against the National
Travel Survey. `cars.drivers` is the share of grown-ups who can drive in households that have a car, and at least one of
them always can.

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
enough to walk there, may still think better of it, and go home when they have had enough. How many are asked, how much
more an invitation is worth than an idle fancy (six times), and how often people let each other down (up to one time in
five) are guesses, listed at the top of `Meetups.cpp`.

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

## How long people stay

Someone who goes out has in mind how long to stay, drawn lopsidedly: most visits are around the usual length for that
kind of place and a few run on all evening. They do not watch the clock. Every ten minutes or so they think about it
again, and may go home early - because what drew them out has been seen to, because the weather has turned, because
they feel ill, because the place is packed or deserted, or because there is work in the morning. At the time they
meant to leave they may put it off, up to three times. The long tail this produces matters: a few very long visits
carry much of the risk of going out at all, and shortening opening hours cuts that tail in a way that a fixed visit
length cannot show.

## What is deliberately left out

Air flow within a room, droplet sizes, surfaces, wind and which way people are facing. Each would cost work every
minute of every run and none would move the answer as much as the uncertainty already in the figures above.
