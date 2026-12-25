# Council: getting people to meet-ups on time

All seven agreed to the ruling below in round 4. The owner has not yet chosen an option.

## Ruling

### Getting people there on time: five options, best first

**1. Leave in time, walk with purpose**
People estimate the whole trip, including waiting for the bus, leave early with a personal safety margin, and turn down meet-ups they can't reach. Every step goes towards the destination, with a regular short pause (one minute in ten), and public transport runs at realistic speeds.
- Cost: small, even with thousands of people; one refit of outside-the-home infection.
- Risk: less time outdoors shifts where people catch it.

**2. Flexible personal schedules (your idea), built on option 1**
People block out their time and lock in commitments; sleep, hobbies and rest can move at any point, and five-a-side at 7 makes drinks at 6 less tempting. Pubs cloud judgement the longer people stay, so they stay on, leave late and may miss what's next.
- Cost: the most building work; cheap to run if blocks are revisited only when something happens.
- Risk: changes who mixes when, and how strongly pubs affect people is an assumption.

**3. Leave in time, walk unchanged**
People leave early and turn down unreachable meet-ups, as in option 1. They still wander, so need bigger margins.
- Cost: small.
- Risk: some arrive too early, others still late.

**4. Better travel only**
Walking and public transport improve as in option 1. People still set off when they do now.
- Cost: small, plus the refit.
- Risk: still late for work, school and clubs, because they leave at the start time.

**5. Hurry or guaranteed arrival**
Late people speed up, or are moved along to arrive on schedule. This hides lateness instead of fixing it.
- Cost: small to moderate.
- Risk: unrealistic travel, so wrong exposure on the way.

**Why pause?** It covers road crossings and slower walkers: about 1.2 metres a second (today 1.1). It is one setting.

**Conditions**
- Record lateness by cause: people's choices (stayed on, left late) or bad travel estimates.
- Travel test: of those who left when a clear-headed estimate said to, at least 90% arrive no more than 5 minutes late (council judgement, not data).
- Lateness by choice is allowed, but reported separately.
- Leaving early for work and school gets its own switch.
- Review all transport speeds together, without counting stops twice.
- Before the refit, fix the outdoor infection fault: it checks nine squares but allows for one, up to about nine times too much.
- No disease figures adjusted by hand.

## Objections and corrections on the way

- Round 2: the walk. Never stepping backwards at full speed was held to be too fast, so a regular pause was added.
- Round 3: all seven agreed the first wording; the owner then added the effect of coming commitments and of pubs, so it was rewritten and voted again.
- Rounds 3 and 4: members found, from reading the code and without running it, that outdoor spread samples nine squares but allows for one.

## Notes for whoever builds it (not conditions)

- Confirm the nine-square fault with an exact test first; a test in tests.cpp uses a 4,000 m radius and must keep working.
- Only people who drink should have clouded judgement, and it should wear off.
- Take the lateness record before the change too. Full vehicles and giving up on the way count as late.
- Fix outdoor spread before comparing options; if it then falls below 3-8%, report it and do not tune it away.
- If options 1 and 2 are both built, refit once, after both. Benchmark at large town sizes.

## Brief

### Council brief: getting people to meet-ups on time

### Question
How should CovidSim-2.0 handle travel so that people heading to a meet-up (or any destination) are not late?
Agree on exactly five options, ranked from best to worst solution, with what each costs and what could go wrong.

### The owner's words (settled; you may not overturn them)
- "Meet ups need to be reconsidered to avoid people being late"
- "if people are heading to a destination the random walk should be fairly weighted/public transport should also make it quicker"
- The owner chooses among the five. Nothing is built until then.

### Facts (check them yourself)
- Code: /home/claude/covidsim-2.0 (stage-7-mixing, the base). Meet-up work in progress: /home/claude/wt/meetups
  (uncommitted, changing while you read). Read only; do not edit, commit, switch branches or run a full build or test
  suite: the machine has 2 cores and other agents are using them.
- Walking: one square a minute, across OR up; a square is 80 m. See Source/Movement.cpp (WANDER is 0.1). A reviewer
  estimates only about 0.82 of a square a minute is progress; this is unmeasured.
- The meet-up estimate of travel time (Meetups.cpp, minutes_to) used straight-line distance. The reviewer's example:
  21 across and 21 up reads as 30 minutes but takes about 51.
- Transport: Source/Transport.cpp plans journeys by bus, light rail, rapid transit and train, with fixed speeds and headways.
  Someone aboard has a grid position that changes only when set down.
- Cars and lifts are being added in parallel on another branch.
- MODEL.md (in CovidSim/) lists what the model must still satisfy. Outdoor and transport shares of infection depend on
  time spent travelling, so a change to walking moves the calibrated figures (infection_chance, outside_the_home).

### Limits
Cost per simulated minute matters. Tests must not depend on luck: Linux and Windows draw different numbers from one seed.
No fitting of disease figures by hand.
- The owner also wants the number of simulated people raised well beyond today (200 default, 600 in Scenarios/market-town.txt), so whatever is chosen must stay cheap at thousands of people.

### Added by the owner during round 2 (their words)
"Can we put a idea to the council, that we let agents adjust their own schedules based on their sleep schedules,
work/school and personal commitments and also hobbies and time to relax etc…"
("Agents" means the simulated people.) Weigh it as part of the question: how it fits with, or changes, the five options,
what it costs per minute at thousands of people, and whether it should be one of the five.

### Owner's correction on the scheduling idea (their words; this replaces "plan once a day" where papers assume it)
"Not necessarily doing the entire plan once a day but allowing the agent to adjust how they block out time during the
day and lock in any given commitments"
So: a person holds blocks of time, commitments are locked, and the rest can be moved, shortened or filled at any point in
the day. Keep it cheap per minute (for example by revisiting blocks only when something happens).

### Owner's further additions, during round 3 (their words; they replied "Yeah" to blocked, lockable days first)
"obviously if they have 5 aside at 7 they may be less inclined to go drinking at 6. also certain places should
encourage longer delays (e.g. pubs will reduce intelligence and judgment ability)"
So: an upcoming commitment lowers the wish to do some things before it; and some places (pubs) make people stay on and
run late because judgement is impaired. The next proposal must cover both.
