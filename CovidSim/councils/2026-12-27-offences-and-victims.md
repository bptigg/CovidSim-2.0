# Offences and victims (council 16, 27 Dec 2026)

Agreed by all four members in round 3; minor fixes folded in. Plan and sample code only; no repo code changed.

Code checked at `91fb506`.

## In plain words

- **A crime being committed sends nobody to prison.** Someone has to find out, report it, and have it written down. Police must then work out who did it and have an officer free to arrest them. A case can stop at any step.
- **Two lists are kept.** The true list has every crime. The police list has only what was reported and written down. Police and government see only the police list; you see both.
- **Who did it.** Known to the victim or a witness: named straight away. Seen by a stranger: some chance. Nobody saw: rarely solved.
- **Victims of assault and theft from the person are adults.** Children are never injured by crime.
- **Any lived-in home can be burgled,** less often with someone in. Violence is possible only if an adult is home.
- **All knock-on effects stay:** lost money, no car, injuries and beds, wariness, places shut by fire.
- **Crimes are rare in a small town.** At one a year per 1,000 people, 100 cases takes about 1,000 runs of the 600-person town for 60 days. Rare crimes will be marked "too few to compare".
- **Nearly every number here is a guess or an unchecked figure.** They are to be varied, not believed.

## The eight offences

Each adult gets at most one intended offence a day (already agreed). From a random minute, the model waits for the first minute they are in the right **setting**, then tests **once**. No target, or put off by who is about, means it did not happen. No second try. Midnight ends it.

Never an offender while dead, asleep (at home, 22:00 to 07:00, the model's own night), on shift, in a car, in hospital, off injured, too ill to go out, or in custody.

| Offence | Setting, then test | Victim or target | Effect |
|---|---|---|---|
| Rule-breaking | A rule in force that they otherwise keep | None | From C2, breaks that rule until midnight |
| Burglary | Away from home. Any lived-in home within 800 m; goes ahead less often if someone is in | A home, not their own or a friend's | Household loses 1 day's pay. If an adult is in, possible violence |
| Shoplifting | Customer in an open shop, supermarket or shopping centre. Fewer staff per customer, likelier | The shop | None; logged |
| Theft from person | Another household's adult in the same building, bus or station, or within about 10 m outdoors | One of those adults | Loses 0.2 day's pay; wary |
| Car theft | Outdoors. A parked, empty car within 800 m; less likely if people are about | Another household's car | No car for 3 to 14 days; no money loss as well |
| Assault | Another adult in the same place, or within about 10 m outdoors. Own household included | One of those adults | Possible injury; wary |
| Criminal damage | Away from home. A building or parked car within 800 m; less likely if people are about | Not their own home or car | Household loses 0.5 day's pay. A few are arson |
| Public disorder | At least 10 adults together, off duty, not at home, work, school or hospital | None | None; feeds the unrest ladder |

- **"About"** means adults outdoors on the target's square, plus adults awake at home on it. So lockdown adds watching neighbours as well as parked cars.
- **Arson** shuts a building for 3 to 14 days, whatever the government reopens. Its staff lose the work. Adults inside may be hurt. Homes stay lived in; burnt cars are lost for good. Hospitals, police and transport stations, and open spaces do not shut.
- **The offender does not travel to the target.** They are counted from where they stand. Crime itself adds no journeys and no infection.

## What a victim goes through

| State | Starts | Ends | What it does |
|---|---|---|---|
| Out of pocket | When discovered | Fades as `hardship` does | Goes to the household. Can push others in it towards theft |
| Injured | At once | 3 to 10 days | Stays home, off work. A few need a bed for 2 to 5 days; with none free, they stay home |
| No car | At once, though noticed later | 3 to 14 days | Walks, takes the bus or asks for a lift |
| Wary | When discovered (theft from the person and assault only) | 0 to 14 days, by keyed luck | Half as many optional trips. Work, study and the food shop go on. Zero days for some |
| Less approval | When discovered | Drifts back | Small `trust` loss for victim and household. None if there is no government |

- Repeat harms: money adds up. For the others, the later end date wins. **Nobody becomes immune.**
- Injured patients use hospital beds but are counted apart from disease patients, so crime cannot trigger lockdown.
- Nobody dies from crime. Homicide is not modelled.

## From crime to outcome

| Step | How it happens | Stage |
|---|---|---|
| **Committed** | Target there and not put off. Goes in the true list | C1 |
| **Discovered** | At once if an awake adult victim or witness is there. Otherwise when an adult of the household, or staff, next arrives or wakes. Shoplifting only if staff notice. Damage in an open space only if seen | C1 |
| **Reported** | One draw per offence. The victim decides; if there is none, whoever saw it decides together | C1; falls with approval from C3 |
| **Recorded** | A second draw: police do not write down every report | C1 |
| **Suspect identified** | See below | Who saw it is logged in C1; police use it in C3 |
| **Police case** | Waits for a free, healthy, on-duty officer. Government priorities first, then oldest. Closed after 28 days unworked | C3 |
| **Arrest** | When the suspect is indoors, off shift and out of vehicles | C3 |
| **Outcome** | Released, fined or sent to court. Court may choose prison | C3; prison itself C4 |

C2 adds what crime does to victims. It changes no step in this chain.

**Identifying a suspect**
- *Known:* the victim, or a witness who saw them, is a friend or shares their home. Named in the report. Still needs an officer to arrest them.
- *Seen by a stranger:* one draw when an officer first works the case.
- *Nobody saw:* one draw, much lower.
- One draw per case, never one a day, or every old case would end up solved. Too few officers means later, or closed, not another try.
- Who sees: an assault victim, or an awake adult in a burgled home, always. A theft victim sometimes. Each other adult present sometimes. Sleepers and children never.
- The wrong person is never arrested. That is a simplification.
- Before C4, a prison sentence is counted as "would have gone to prison" and the person is released.

**Violence at home** gets no special rule. It is an assault that happened to be at home, reported by place.

**No government:** the true list still runs. Reports show "not recorded", never 0. In C1 and C2 a town with a government is assumed to have someone taking reports. From C3, police switched on but no station also shows "not recorded", with a warning on loading.

## What each record holds, and who sees it

| Record | Holds | Seen by |
|---|---|---|
| True list | Offence, minute, offender, victim, place, who was about, baseline or pressure, whether it happened, and how far it got and when | You, and the modeller's files |
| Police record | Number, offence, when reported, place, victim, whether there is a description, suspect if named or found, case status | Police |
| Government's figures | Recorded offences this week and last, by type, by **day reported** | Government. No rule uses them yet |

- Attempts that came to nothing are kept in the true list, marked, and never counted as crime.
- One incident makes one record. A burglary with violence is a burglary with an injury noted.
- Rule-breaking has its own column everywhere and is never added to crime.
- **On screen, per person:** burgled, car stolen, injured, wary, and until when. **For the town:** committed, discovered, reported and recorded side by side. A "government's view" shows recorded only.
- A crime found the day after a run ends is shown as "not yet discovered", not as missed.

## Base rates

- Solved so that **expected recorded** crime in the no-restrictions run matches a checked source, passing through every step above. Solved again for each varied setting, **never between plans**. Rule-breaking has no source and is varied.
- **How, without thousands of runs.** In `Tools/crime_rates.cpp` only, every adult *pretends* to try every offence every day, and nothing happens. Each pretend success counts by that person's real chance. It uses keyed luck only. From C2 effects shift things a little, so repeat with effects on until the target is met within 2%.
- **Match like with like.** The police figure must be for homes, not shops, for burglary; theft *of* cars, not from them; and adult victims where possible. The recording share must be for the same years as the police figure.
- If a target needs more than one offence per person per day, the setting is wrong. The tool must say so rather than cap it.
- Recorded crime then matches by construction. **The true level depends on the unsourced noticing and reporting rates,** most of all for shoplifting.

## Disagreements settled

- **Judged once or a three-hour window with retries?** Once. The ruling stands, and a retry would favour people who move about most.
- **Nearest home, or any in reach?** Any, equally. One made-up number instead of two.
- **Occupied homes: chosen less, or put off?** Put off, after choosing. Otherwise, with everyone at home, burglary would not fall at all.
- **Assault likelier with few others about?** No, by default. Nothing supports it, and it would build in more violence at home. A dial allows it, starting off.
- **Do witnesses raise reporting?** Not at first. The survey's rates already include crimes others saw. A dial starts at 0.
- **Second draw for police recording?** Yes, as survey and police counts differ. It stays at 1 until its figure is checked.
- **Rule-breaking reports?** Public reporting starts at 0 and is varied. From C3 police may see it themselves.
- **Wary of one place, or in general?** In general. Simpler, and no evidence for either.
- **One harm per victim per day?** No cap. It would hide repeat victims.

## Changes to the ruling and plan

1. Burglary was "empty home". Any lived-in home now, by the owner's answer.
2. Assault and theft victims are adults only. Assault is the owner's answer; theft is the clerk's reading and can be changed.
3. Arson: "anyone inside may be injured" becomes **adults** inside. The council's reading, open to change.
4. "A later eligible minute" now has a meaning: the first minute the offender is in the right setting.
5. Discovery, and police recording, are new steps between "true" and "recorded". The plan had one reporting rate.
6. Identifying a suspect is new. The ruling went from recorded crime to arrest.
7. Shoplifting looks at staff per customer, not just few customers.
8. New keyed purposes 203 to 212: target, go-ahead, noticed, report, recorded, harm, wary, identified, outcome, seen. Never renumber.

## Numbers

**Unsourced, all to be varied**

| Number | Start | Vary |
|---|---|---|
| Reach; "near" outdoors | 800 m; 10 m | half, double |
| Goes ahead with someone in; violence if an adult is in | 0.3; 0.1 | 0.1 to 1; 0 to 0.2 |
| People about that halve damage or car theft | 2 | off, 1, 5 |
| Staff per customer that halves shoplifting | 0.5 | off, 0.2, 1 |
| Staff notice; theft victim sees; each other adult sees | 0.2; 0.3; 0.2 | 0.05 to 0.6 |
| Gathering size | 10 | 5, 20 |
| All money losses together | x1 | 0, x5 |
| Days off, no car, shut, wary | as above | half, double; wary from 0 |
| Injured who need a bed; hurt in arson | 0.05; 0.05 | 0 to 0.17; 0 to 0.2 |
| Arson's share of damage | 0.02 | 0 to 0.05 |
| Victim's trust loss | 0.02 | 0, 0.02, 0.05 |
| Repeat-burglary boost and its days | 0; 30 | x2, x4 |
| Reporting: shoplifting once noticed, disorder, arson | 0.5, 0.5, 0.9 | 0.2 to 1 |
| Solved: stranger; unseen | 0.1; 0.02 | 0 to 0.3; 0 to 0.05 |
| Cases per officer, outcome shares, reporting fall with approval | set in C3 | from 0 |

**Have a source, but the clerk has not checked it** (read through a summarising tool)
- Police came to know (England and Wales survey, 2009/10): burglary with loss 84%, car theft 90%, assault 56% for wounding and 39% for minor or no injury (which simulated injuries count as wounding is unsourced; minor injuries use 39%), damage 35%, theft from person 33%. Used as starting reporting rates.
- Police wrote down (2014 inspection): burglary 89%, damage 86%, violence 67%. Violence was 93.6% in 2025.
- Injury in 42% of violent incidents (year to March 2023): the starting value, not the earlier 30%. A&E was 7% of all violent incidents, about 17% of those injured, attendance, not admission; used only as the upper end of the bed range.
- Average losses (2019/20, since replaced) suggest burglary costs about 9 times a personal theft, not 5 times. Hence the loss dial.

## Checks that can fail

1. **Same run.** Crime off, or C2 effects off, changes any fingerprint line. Fail.
2. **Order.** For any offence, recorded exceeds reported, reported exceeds discovered, or discovered exceeds committed. Fail.
3. **Full houses.** In a fixed test, put someone in every home: expected burglary must fall to 0.3 of the empty-town figure. If it does not fall, the choice is hiding the effect.
4. **No peeking.** Change the true offender of an unseen, unidentified crime: the police and government files must not change by a byte.
5. **No adult, no victim.** Fail if any child is ever an assault, theft or injury victim, or any dead person a victim or offender.
6. **Reported does not mean prison.** With no officers there are no arrests, and with reporting at 0 no records. In C1 and C2, with base rates held, changing reporting must leave the true list exactly the same.
7. **Burnt means shut.** Fail if anyone, staff included, enters a burnt building, or if reopening shops opens it.
8. **Runaway.** With losses at x5, theft over 180 days must level off. If it is still climbing, the theft, hardship, theft loop is too strong.
9. **Injured people are not disease patients.** Fill beds with injured in a town with no disease: the government's `in_hospital` stays 0.
10. **Not run until checked:** the direction of recorded change under stay-at-home. The figures found (year to March 2021) all fell, except public order, up 5%. That year mixed several sets of rules.

**Reported, never tuned to:** share of burglaries with someone in (a survey says over half); share of assaults at home; repeat burglary. Offences with under 100 expected cases across all runs read "too few to compare".

## Traps for whoever builds it

- `Simulation::step` lets staff in without asking `serving`, so staff would walk into a burnt building. `due_at_work` must also see the damage, or pupils and staff wait at the door all day; people already inside must be put out. Use the plan's one `shut()`.
- `Places::enter` marks every non-staff person in a hospital `in_hospital`, and that also sets `had_care`. An injured person who is also ill would look as if their disease had been treated. Add an injury flag.
- There is no money, goods or real household in the model. A household is people sharing a house number, and money needs the plan's `Money` (A1).
- A stolen car must also clear `taken_by`, `left`, `space`, `walking_to`, `walking_along`, and the `waiting_for` of anyone expecting it, or someone is stranded.
- Squares list people indoors as well. Check `get_inside() == NOWHERE` before calling anyone outdoors. A square is 80 m wide, so sharing one is not "near": at 10 m each person on it is near about 5% of the time.

## Sample code

**SAMPLE.** The parts below are excerpts. The full versions compile alone (g++ 13.3) in `scratch/`, not in the simulation. `keyed::luck` and the `Crime` names are planned, not yet in the repo. `pick` and `how_far` were tried on 400,000 made-up cases.

**Choose first, then ask whether to go ahead.** Folding "someone is in" into `pull` would be the mistake check 3 looks for.
```cpp
struct target { uint32_t id; double pull = 1; double go = 1; }; // pull: repeat boost. go: 1, or less if someone is in or watching

for (const target& one : there)
{
	if (one.pull <= 0) continue;
	double wait = -std::log(1 - keyed::luck(mine, one.id, day, purpose::CRIME_TARGET)) / one.pull; // mine: seed and offender, scattered
	if (best == nullptr || wait < soonest || (wait == soonest && one.id < best->id)) { best = &one; soonest = wait; }
}
if (best == nullptr) return std::nullopt;                                                       // logged: nothing there
if (keyed::luck(seed, offender, day, purpose::CRIME_GO_AHEAD) >= best->go) return std::nullopt; // logged: put off
return *best;
```
Tried with `go` at 0.3: all four homes empty 1.00 go ahead, half full 0.65, all full 0.30. The order of the list, or someone else leaving, never changed the choice.

**Discovery comes first, and each draw is made once.** Call it when the crime is discovered, not every minute.
```cpp
if (!discovered) return stage::HIDDEN;
if (keyed::luck(seed, offender, day, purpose::CRIME_REPORT) >= reports) return stage::DISCOVERED;
if (!anyone_to_tell) return stage::DISCOVERED; // no government: show "not recorded", not 0
return keyed::luck(seed, offender, day, purpose::CRIME_RECORD) < writes_down ? stage::RECORDED : stage::REPORTED;
```
`day` is the day of the offence, not of discovery. A lower `reports` can only lose reports, never add one.

**The police record cannot hold the answer.**
```cpp
struct police_record // no offender and no true number in it, so nobody can peek by accident
{
	uint32_t number = 0, reported = 0;
	uint8_t what = 0;
	int place = -1, victim = -1;
	bool description = false; // somebody saw who did it
	int suspect = -1;         // empty until named or identified
};
```
Only `Crime` keeps the link to the true list. Police code asks it once per case and gets a suspect or nothing.

## Added by the owner after the vote: crime damages friendships

The council did not vote on this section. The owner asked for it; the details are the clerk's proposal and can be changed.

**Today** a friendship has no number: `resident::friends` is a plain list, the same in both directions (`Behaviour.h`).

**Add** a strength from 0 to 1 beside each friendship, kept equal on both sides. Every friendship, including new ones, starts at 1. Stage C2, under `crime.effects`.

**When it drops.** Only when the victim **knows** a friend did it: named when the crime is discovered, or identified later. An unsolved crime changes nothing.

| Offence by a friend | Strength lost (unsourced, varied from 0) |
|---|---|
| Arson | 0.8 |
| Assault | 0.6 |
| Theft from person, car theft | 0.5 |
| Other criminal damage | 0.4 |

Burglary already skips friends' homes. Household members who are not on each other's friend list have no number and are unchanged.

**What it does.** A weaker friendship means fewer visits, invitations and lifts between the two, in proportion to its strength. It recovers by 0.005 a day (unsourced). At 0 they have fallen out for good. "Friend" for naming suspects and for worry about someone close means strength above 0. Club membership is unchanged.

**Keeping the same-run check.** The list is not shortened and no extra draw is taken from `rng`. A friend is picked as today and then dropped by keyed luck, so at strength 1 nothing changes.

**SAMPLE, not compiled.** `strength` runs beside `friends`; `FRIENDSHIP` is a new keyed purpose.
```cpp
//at each place a friend is used: calling on them, asking them along, taking a lift
bool Behaviour::still_keen(size_t person, size_t slot, uint32_t minute_count) const
{
	double strength = m_people[person].strength[slot];
	return strength >= 1.0 || keyed::luck(m_seed, (uint32_t)person, minute_count, (uint32_t)keyed::purpose::FRIENDSHIP) < strength;
}
```

**Checks that can fail.** With no crime, every strength stays at 1 and the run matches. The two sides of a friendship are never unequal. An unsolved crime changes no strength. A pair at 0 never visit, invite or give each other lifts.

**On screen:** each friend with their strength, or "fallen out".
