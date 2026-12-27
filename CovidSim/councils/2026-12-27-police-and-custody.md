# Police and station custody (stage C3): the council's proposal

27 December 2026. Plan and sample code only; the repository is unchanged. Code read at `91fb506`.

Vote: all four members agreed, with no major objections. Their small fixes are included.

## In plain words

- **A recorded crime becomes a police case.** An officer checks it, works on it, and if there is a suspect, arrests them. The case can stop at any step, and the log says which.
- **There are no courts.** When police finish holding someone, one of three things happens at once: no further action, a fine, or prison.
- **Prison needs a serious or repeat crime.** **A prison always exists,** off the map. If the scenario does not name one, the program builds one to fit the scenario.
- **Police work with no government.** They need a police station on the map. With no station, crime shows as "not recorded".
- **Two officers for a 600-person town.** That covers 80 of the 168 hours in a week. Neither officer works nights (00:00 to 08:00), so nothing is screened or arrested then. Today's shift rules would leave them both off on Monday and Tuesday, so police need their own rota.
- **Expect very few arrests,** perhaps one in a 60-day run (a member's estimate from memory, not checked). Police results need many runs.
- **At the starting settings, fining rule-breakers barely changes infection.** A fine stops that day's breach, but without patrols few people are caught.
- Almost every number is a guess, to be varied and not believed.

## The chain, step by step

| Step | What happens | Ways it can end here |
|---|---|---|
| 1. Recorded | As already agreed. Reports are taken at any hour. The case waits for an officer | Never recorded |
| 2. Screened | First job for a free officer, 10 minutes. If nobody saw the offender, one small chance (0.02) of finding them | **Closed: nothing to go on** |
| 3. Victim asked | One draw, when casework starts. They may drop it. No draw for arson, or where there is no victim | **Closed: victim withdrew** |
| 4. Worked | 4 hours of officer time. If a stranger saw the offender, one draw (0.1) at the end. If named, there is no draw | **Closed: not identified** |
| 5. Arrest | Needs an officer free at the station, a free cell, and a suspect who can be taken (below). Uses 2 hours of officer time | **Closed: not caught, or the suspect died** |
| 6. Held | 6 to 22 hours, 14 on average, never over 24 | Leaves early if badly ill |
| 7. Outcome | One draw when the holding ends | **No further action, fine, or prison** |

A case that no officer has touched for 28 days is closed as **out of time**. That includes a named suspect who could not be caught. Withdrawn and closed cases still count as recorded crime.

**Which case first.** New cases are screened first. Then: the priority offences, then cases with a named suspect, then the oldest. The government chooses the priorities; the default is violence first, and police with no government use that default.

**An officer is free** when on shift, inside the station, and not on another case. One officer works one case at a time. If their shift ends, the case keeps its progress and waits for the next officer. Officers who are ill stay home as other workers do, and no work gets done.

**Who can be arrested.** Someone indoors, not at work, not in a car, bus or station, not waiting for a lift, and not in hospital or needing a bed. If the suspect cannot be taken, the officer moves to the next case.
- A mildly ill person can be arrested. This is one way infection gets into the cells.
- The suspect is moved straight to the nearest station with a free cell. The arresting officer's journey is not drawn.
- One arrest covers every open case where that person is the known suspect. They get one outcome, for the most serious.

**While held** they miss work and lose that pay. They keep their job. They cannot visit, be visited or accept invitations. A household left with no adult at home is counted in the log; the children carry on as normal.

**Falling badly ill in custody** ends it: the outcome is decided there and then, and they look for a hospital bed like anyone else.

**After release** they make their own way home. A friendship suffers only as already agreed, when the victim knows who did it. The arrest itself adds nothing.

## Who can get what

| Offence | No further action | Fine | Prison |
|---|---|---|---|
| Rule-breaking | Not caught, or a warning | On the spot, no arrest | **Never** |
| Burglary | Yes | Yes | Yes: always counts as serious |
| Assault | Yes | Yes | If someone was injured, or a repeat |
| Arson | Yes | Yes | Yes: always counts as serious |
| Other criminal damage | Yes | Yes | Repeat only |
| Car theft | Yes | Yes | Repeat only |
| Theft from person | Yes | Yes | Repeat only |
| Shoplifting | Yes | Yes | Repeat only |
| Public disorder | Yes | Yes | Repeat only |

- **Repeat** means this person was already fined, or given a prison result, for a crime earlier in the same run. Rule-breaking fines do not count. Nobody starts with a record, so short runs will show few repeats.
- **The odds are the same for every crime:** half end in no further action. For a serious or repeat crime, 20% of all outcomes are prison and 30% a fine. For the rest, 50% are a fine.
- **A prison is always there** (owner). It is off the map; if the scenario does not set one up, the program builds it. So police (C3) and prison (C4) are released together, and no prison result goes unpunished. C4 settles its size, staff, sentences and what happens when it is full.
- **A fine** is taken from the household once and fades as `hardship` does. It is not paid to the victim.
- In real life a police fine covers only small shoplifting and damage. Fining burglary, car theft or assault this way is the price of having no courts, which the owner accepted.

## Breaking infection rules

Works from C2, when a breach has effects, and only with a government that has a rule in force and fines switched on.

1. The breach begins somewhere other than the person's own home.
2. If an officer is free at that minute, one draw (0.02) decides whether police notice.
3. If they do, it is a warning or a fine, half each. The officer is busy for 15 minutes. It is never queued.

**A fine stops the breach** (owner): the person stops breaking that rule for the rest of the day. A warning leaves it to carry on as agreed in C2. So enforcement can now cut infection directly.

## What the government sets, and what it does

| Setting | Effect |
|---|---|
| Police level: the share of duty time spent on crime, 0.2 to 0.8, start 0.5 | A job of 4 hours takes 8 hours on duty at 0.5. It never hires or sacks anyone |
| Priorities | Which offences are worked first |
| Fines for breaking infection rules, on or off | As above |

With no government the level stays at 0.5 and there are no rule fines. **A higher level looks free,** because the rest of an officer's day is not modelled. Reports must say this, or every plan will choose 0.8.

**Approval.** Reporting falls as approval falls, by a strength that starts at 0. Each rule fine makes the person fined feel less fairly treated. The approval rules already make a loss hit harder when approval is low, which delivers ruling section 7. Arrests and unsolved cases do not move approval: there are too few to measure.

**Deterrence** starts at 0. When turned up, it reduces only the part of offending that comes from pressure, by how much police time there is for each resident, and only where there is a station with officers:

`strength = (level x officer hours a week / residents) / (0.5 x 80 / 600)`
`pressure part is multiplied by 1 - min(1, deterrence x strength)`

So 2 officers for 600 people at level 0.5 give a strength of 1. The formula is printed with results. It was written after the vote, from one member's suggestion.

## The station

- A new place type, `police`, added at the end of the list. ("Station" already means a bus or train stop.) Always open, never shut by an order. Default: 2 officers, 2 cells.
- **Officers never use up a cell** and are never turned away.
- **One shared room for now.** Officers and people held share its air. Separate cells and staff teams wait for C4. The model's 28 times multiplier for places outside the home is left out here, and results are shown with it too.
- **People will often be held with no officer in the building,** which real police would not do. The clock runs on and the outcome still happens. The log counts those hours.
- A placed station takes workers from other jobs even with police switched off, so adding one to the market town is a separate change with new reference numbers.

## Where members disagreed

| Question | Decision | Why |
|---|---|---|
| Should government set the priorities? | Yes | Three to one, and ruling section 7 says so. A fixed order would remove a plan choice |
| Oldest or newest case first? | Oldest | Three members by round 2, and it matches offences.md. Newest first would leave old cases to rot unseen |
| Close cases with no name and no description at once? | Yes, **after the one small draw** | The owner said such cases are "rarely" solved, not never |
| Is the police level a dead dial? | Keep it, with an overload test | It probably does nothing at 600 people. The run must say so when that is true |
| Approval effects of policing | Rule fines only | Ruling section 7 needs one effect. Fines can become common if noticing is turned up; arrests cannot |
| Accept hours with no officer? | Yes, but not whole days | Two officers cannot cover a week. Two empty days in a row would only be an accident of the rota code |

## Numbers

"Read" means the head opened the page through a tool that summarises it. **Nobody has checked these against the full documents.** The starting value is still a choice, even where a source informs it.

| Number | Start | Vary | Where from |
|---|---|---|---|
| Officers | 2 | 1 to 6 | Owner. England and Wales had 241 per 100,000, about 1.4 for 600. Read: [workforce, March 2025](https://www.gov.uk/government/statistics/police-workforce-england-and-wales-31-march-2025/police-workforce-england-and-wales-31-march-2025) |
| Longest hold | 24 hours | fixed | Model simplification; real extensions exist. Read: [PACE section 41](https://www.legislation.gov.uk/ukpga/1984/60/section/41) |
| Average hold | 14 hours | 7 to 20 | 13.9 for adults, 8 forces, 2019 to 2021. Read: [Nottingham study, 2023](https://www.nottingham.ac.uk/research/groups/criminal-justice-research-centre/documents/analysis-of-custody-record-data-final-report-october-2023-002.pdf). The 6 to 22 spread is a guess |
| No further action | 0.5 | 0.3 to 0.7 | 49.9% of adults, same study. The real ones were not decided on the spot |
| Prison, if serious or repeat | 0.2 | 0 to 0.5 | Guess |
| Victim withdraws: assault | 0.4 | 0 to 0.6 | Victim does not support action, violence with injury: 39.5% of all outcomes. Read: [crime outcomes, 2025 to 2026](https://www.gov.uk/government/statistics/crime-outcomes-in-england-and-wales-2025-to-2026/crime-outcomes-in-england-and-wales-2025-to-2026) |
| Victim withdraws: other crimes | 0.2 | 0 to 0.5 | Guess |
| Extra withdrawal if a friend or relative did it | x1.5 | x1, x2 | Guess |
| Identified: stranger; unseen | 0.1; 0.02 | 0 to 0.3; 0 to 0.05 | Guess, already agreed |
| Screening; casework; arrest | 10 min; 4 h; 2 h | half, double, x10 | Guess |
| Police level | 0.5 | 0.2 to 0.8 | Guess |
| Closed if untouched | 28 days | 14, 56 | Guess, already agreed |
| Cells | 2 | 1 to 6 | Guess |
| Fine for a crime | 1 day's pay | 0, 0.5, 3 | Guess. Older Home Office guidance sets £90 for shop theft up to £100 and damage up to £300; current use not checked. Read: [Home Office guidance](https://assets.publishing.service.gov.uk/government/uploads/system/uploads/attachment_data/file/403812/penalty-notice-disorder-police-guidance.pdf) |
| Fine for a rule breach | 0.5 day's pay | 0, 1, 3 | Guess. Real fines began at £60 and doubled each time; doubling is left out. Read: [police fines report, 2023](https://blogs.ed.ac.uk/edinburghlawschool/wp-content/uploads/sites/8261/2023/03/NPCC-Report-March-2023-final-1.pdf) |
| Breach noticed; fined not warned; time taken | 0.02; 0.5; 15 min | 0 to 0.2; 0 to 1; half, double | Guess |
| Fairness lost per rule fine | 0.02 | 0 to 0.05 | Guess |
| Reporting's fall with approval; deterrence | 0; 0 | 0.5, 1; from 0 | Guess |
| Station air and closeness | as an office | half, double | Guess |

**To print beside results, never to tune to.** Share of recorded cases ending in a charge, year to March 2026 (crime outcomes page above): home burglary 5.0%, vehicle theft 2.8%, shoplifting 23.2%, public order 9.8%, violence with injury 8.6%. A charge is not the same as our "fined or prison". For rule fines: England gave about 25 per 10,000 adults over 14 months (fines report above), or roughly one in a 600-person town.

## Where a builder could go wrong

New code goes in `Source/Police.{h,cpp}`, settings in the `CRIM` section, switch `crime.police`. All luck is keyed and drawn inside `Crime`, so police code never sees the true offender. New purposes go after `FRIENDSHIP`: withdraw, hours held, breach noticed, warned or fined. "Outcome" (211) already exists.

**1. The rota (arithmetic tried alone).** `give_shift` in `Population.cpp` gives the first two workers the same two days off, and shifts of 00:00 to 08:00 and 08:00 to 16:00. For police only:
```cpp
bool police = work.type == building_type::POLICE && !work.station;
uint32_t shift = ... (uint32_t)((which_worker + (police ? 1 : 0)) % work.shifts);                      // day, evening, then night
int first_day_off = (int)((police ? which_worker * DAYS_OFF : which_worker / work.shifts) % DAYS_IN_WEEK); // Mon-Tue, then Wed-Thu
```
| Officers | Hours covered of 168 | Days with an officer, today's rule | With this rule |
|---|---|---|---|
| 2 | 80 | 5 | 7 |
| 4 | 128 | 6 | 7 |
| 6 | 144 | 6 | 7 |

**2. Making the arrest (not compiled).** Do this right after `cars.run_cars` in `Simulation::step`. Any earlier or later, someone about to drive off is still in the cars' list, and would be driven out of the station.
```cpp
behaviour.give_up(suspect);
places.leave(agent);
world->edit_agent_location({ station.x, station.y }, agent); // never set_location: it leaves them on the old square's list
places.enter(which, agent, false);
```
**3. Keeping them there (not compiled).** In `Behaviour::where_to_be`, after the "needs a bed" part and before anything else. Also make `free_then` and `may_meet` say no, and `working_now` say no, or an officer held in their own station counts as on duty.
```cpp
if (m_police != nullptr && m_police->holding(person) != NOWHERE) { give_up(person); return m_police->holding(person); }
```
**4. The outcome (compiled and tried alone).** One draw, prison at the bottom. Changing the prison share then never changes who is let off.
```cpp
ending how_it_ends(double luck, double punished, double prison, bool serious, bool repeat)
{
	if (luck >= punished) return ending::NO_ACTION;
	return (serious || repeat) && luck < prison ? ending::PRISON : ending::FINE; // settings check: prison <= punished
}
```
**5. Smaller traps**
- Count cells from the list of people held, not from who is in the building. `Places::enter` counts everybody, so give police an exception there.
- `built_for`, which sets the size of the room, should be cells plus officers.
- `usual_staff` would give a small station 1 officer. Police need their own line, giving 2.
- `air_in` treats an unknown type as a house, and `Infection` applies the 28 to anything that is not a home or car. Both need a police case.
- On release call `places.leave` first: someone with no home would otherwise wander while still counted inside.
- Death, a hospital trip and release must all free the cell.
- `give_up` leaves accepted meet-ups in the list. Test that a released person does not set off for a stale one (a precaution, not a traced bug).

## What changes in earlier documents

| Document | Was | Now |
|---|---|---|
| Ruling 8 | Release, fine or delayed court | No further action, fine or prison, on the spot |
| Ruling 9 | Station cells' air by group within the room | One shared room until C4 |
| offences.md, chain | Sent to court; court may choose prison | No court. Screening and withdrawal are new steps |
| offences.md, "No government" | Reports show "not recorded" | With police on and a station placed, they are recorded. With no station, still "not recorded" |
| offences.md, order of cases | Priorities, then oldest | Priorities, then named suspect, then oldest |
| Plan, C3 | Delayed court; lasting group ids needed first | Court dropped; group ids move to C4 |
| Round 1 working choice | Delayed court, which can fine | Dropped by the owner |

Base rates are solved again for C3, as already planned.

## Checks that can fail

1. **Same run.** `crime.police` off changes any fingerprint line, in a town with or without a station. Fail.
2. **Every case ends once.** Recorded cases must equal open cases plus each kind of closed case plus outcomes. Fail if not.
3. **Nobody stranded.** Over 60 days with many forced arrests, everyone released gets home or carries on with their day. Include someone with a car parked at the pub, someone waiting for a lift, someone about to drive, someone with no home, and an officer. Every square's list still matches where people are.
4. **Never over 24 hours,** never more people held than cells, and no officer refused entry with the cells full.
5. **No peeking.** Changing the true offender of an unsolved case leaves the police file identical.
6. **Prison only when allowed.** Any prison result for rule-breaking, or for a first small crime, fails. Every scenario has a prison, named or not.
7. **Overload.** In a fixed test with far more cases than officers can work, and cells never full, raising the level from 0.2 to 0.8, or officers from 2 to 6, must finish more cases. If not, the dial is dead. In ordinary runs print **"police capacity never bound"** when no case ever waited for an officer who was on duty but busy.
8. **No officer, no arrest.** With every officer ill, nothing is screened or arrested, and cases close at 28 days.
9. **Every day has an officer** on the rota, with two healthy officers.
10. **The ruling's own test.** Deterrence 0, warnings only (a fine now stops the breach), effects on approval and money off: changing enforcement must leave true rule-breaking within seed-to-seed noise.
11. **No government.** With a station, cases are recorded and arrests happen, but there are no rule fines and no fairness loss. Without one, "not recorded", never 0, and a warning on loading.

**In the log and on screen.** Each case with the step where it stopped; officer hours on duty; days with a case waiting; hours held with no officer in the building; people held while infectious, and infections caught in the station. On a person: "held until 14:20". On the station: officers in, cells used, cases waiting. The government's view shows recorded crime only.

## Left to later stages

- **C4 (released with this):** prison itself, who leaves town and for how long, separate cells, staff teams, their air, and what happens when cells or prison are full.
- **C5:** police at riots. **Later:** visible patrols, doubling fines, people who refuse to pay.

## Decided by the owner after the vote

- A prison always exists off the map, built by the program if the scenario names none.
- A police fine stops that day's breach.
- Burglary, arson and injury assault can mean prison on a first offence; other crimes only on repeat.

The council did not vote on these. Releasing C3 and C4 together is the clerk's reading of the first one.

## Not settled

1. How much a higher police level should cost.
2. Whether police and people held should wear masks when masks are ordered. For now they do not.
3. Whether two officers are ever short of time. The guess is no, so in small towns the number of officers may matter only through the hours nobody is there.
