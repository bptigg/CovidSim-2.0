# Plan: build approval, then crime

Agreed by the council on 27 December 2026: all seven agree there is no major objection. Their minor notes are folded in below. Plan and sample code only; the repository is unchanged.

Code base: `91fb506`.

## In plain words

- Today a fixed 80% obey every rule. This makes it depend on **what each person thinks of the government** and **how frightened they are**.
- Approval has five parts: trust, worry, patience, money and fairness. All five go live together. Each can be switched off.
- **First it is only written down.** Then masks, mixing and staying in start to listen to it. Then the vaccine. Then the government hears about it. Then crime.
- **Hospitals get a patient-bed limit.** Full beds never keep staff out, and staff never use up beds. With no free bed, a sick person stays at home, as now. They are counted, and it can cost the government trust.
- **People can follow some rules and not others.** A dial, `mix`, sets how much. At 0 it is today's single list of people.
- **Fear works by itself as well.** Someone frightened who distrusts the government can still stay in, even with no order.
- **A town with no government still gets scared.** People see more of their neighbours falling ill. Where there is a government, its case counts are extra news on top.
- With approval off, or on with its strengths and `mix` all at 0, a run is **exactly** the same as before. A tool checks every person every hour.
- **None of the strengths comes from data.** They are guesses to be varied. The model can say "if approval matters this much, then...". It cannot say how much it matters.
- Crime follows in five steps: count it, let it hurt people, police, prison, riots.

**What has been tried.** The core of stages A0 to A4, with the hospital beds, was built in a scratch copy, not in the repo. Not built: the daily `approval.csv`, the log of people turned away, the CMake entries, the documents, A5, and crime beyond two small functions.

- It compiles. All 283 existing tests and 10 new ones pass, on Linux only.
- **Same run.** Hour by hour for 20 days it matched the untouched code, both with approval off and with approval on at strengths 0 and `mix` 0. Market town, 30 ill at the start, 2 seeds each:

| Setup | Orders in force | Doses given |
|---|---|---|
| Ordinary rules | 17 of 20 days | 422 and 437 |
| Full lockdown | every day | 424 and 441 |
| No mixing, but no stay-at-home | every day | none |
| No government | none | none |
| 6-place hospital, no government, disease.hospital_chance at 0.6, beds not set (seed 1) | none | none |

- **The check can fail.** On seed 1, every strength and `mix` changed the run in a setup where it should. With no government only fear did, through avoiding mixing and staying in. The vaccine strengths took until day 20 to show, because a vaccine takes 14 days to work.
- **Beds.** With `beds=6` set, that small hospital did hold 6 patients with staff beside them. One seed, no government: 39 people were turned away, against 60 when staff and patients shared 6 places.
- No approval, fear or crime figures from an outbreak have been looked at, so the failure rules below still come first.

The full trial code (`approval.diff`, 1281 lines, `fingerprint.cpp` and `CrimeDraw.h`) is kept in the working session only, not in the repo. The samples below are excerpts.

## Open points, settled

| Point | Settled as | Why |
|---|---|---|
| Who owns approval | `Simulation`. `Governance` and `Behaviour` only read it | Fear and crime need it in a town with no government |
| When it updates | Midnight, before the government speaks, about the day just ended | No circle: today's orders are judged tomorrow |
| Combining parts | Plain average of all five. A part switched off stays at its usual level and still counts | Switching one off does not change how strong the rest are. Weights would only repeat what each part's size already does |
| Where worry goes | Both places. A part of approval, and a separate `fear` that acts directly with its own strength | The owner asked for both. Two strengths let us test one, the other, or both |
| Does the loss/gain rule apply to fear | No. It applies to all five parts, not to `fear` | Fear is of the disease, so disliking the government should not blunt it |
| Town with no government | No testing or reporting there. Everywhere, people notice the share of the town that is visibly ill, and a **rise** over a week frightens them. Reported cases come on top | Owner's answer. The same eyes in every town keeps comparisons fair |
| Who is visibly ill | Everyone infectious, as `Behaviour` treats them today. One function, `visibly_ill()`, to change when some cases have no symptoms | Those still incubating go unnoticed already |
| Fear with no order | People keep to stay-at-home, or avoid mixing, by themselves. No masks unasked | Reuses today's rules for staying in. Unasked masks can come later |
| Fairness | Counts only days lost **above** the town's average, over about a fortnight | Otherwise most people gain fairness from a closure |
| Vaccine | Asked once, when a dose is there for them. No second ask | Asking daily would slowly turn everyone into a yes. Re-asking can be a later setting |
| Loss x (1.5 - approval), gain x (0.5 + approval) | Kept as the owner agreed. A `lopsided` dial goes down to 0 for testing | A scenario is refused if the drift back is too weak to stop people piling up at the ends |
| Trust | Down when an order is reversed within 14 days of its last change. Up slowly when orders have been steady for 14 | At most one trust loss a day, the worst of them, so a missing bed and a reversal do not add up |
| Hospital beds: the limit | Each hospital has `beds`, for patients only. Staff always get in, however full it is, and take up no beds. The government's `hospital_beds` counts them too | **Settled by the owner.** Today `Places::enter` counts patients and staff against one `capacity` and turns away either, so a full hospital can lose its next shift |
| Hospital beds: old towns | A saved town with no `beds` set behaves exactly as before. A hospital newly placed in the editor gets beds equal to its capacity | Every new town has the owner's rule, and the same-run check still works. **The fix does not reach an old town until its beds are set** |
| Hospital beds: turned away | Counted once per illness and logged. Trust falls for the person, their household and friends, and for the whole town by the share who needed a bed and had none. Both strengths start at 0 | Owner's comment; counting and trust are the clerk's reading. Version 1 wrongly said "overfull" cannot happen |
| Beds and trust with no government | Still counted, but trust does not move | There is nobody to blame |
| Patience | Falls while a restriction **applies** to you, obeyed or not. Recovers by the drift | If only obeying tired people, they would rest by giving up, then obey again |
| Lost pay | Staff of places shut under hospitality or shops. Offices and schools keep paying | Office staff work from home; schools paying is an assumption |
| Leaks, short notice | Not built. `nudge()` is the hook | Nothing in the model leaks yet |
| Group differences | None. Usual level varies by a keyed number per person | Ruling and MODEL.md |

## Stages

Each is its own branch and pull request, with tests first and all three CI builds green.

**A0. Same-run check.** New `Tools/fingerprint.cpp`, `Source/Keyed.h`. Add to `Makefile` and `CMakeLists.txt`.
- Each line also says which orders were in force and how many doses were given. **A match while nothing was ordered proves little**: with only the default first case, the market town under ordinary rules may never order anything. So the runs start with an outbreak (`ill=30`).
- The first reference is the merged commit after parking and before A0b; after the market town's beds commit, new reference numbers replace it. Build the same file in both trees with the same compiler and flags.
- Tests: two runs match; one changed setting does not.
- *Before next:* the reference numbers are saved for 4 setups (ordinary rules, full lockdown, no-mixing without stay-at-home, no government) x 3 seeds x 20 days, each with an outbreak, and each government setup had orders in force. If parking changed behaviour, 91fb506 is no longer the reference.

**A0b. Hospital beds.** Change `Shared/Scenario.{h,cpp}` (`beds`, section `BEDS`), `Editor`, `EditorCommands` (`beds=N`), `Places` (`has_room`), `Behaviour` (`look_around`, the no-bed branch), `Governance`, `Output`, `FORMAT.md`.
- Tests: fill every bed, then all the staff still get in; staff in first take no beds; a hospital with no `beds` set is as before; save, script and undo; people turned away are counted once an illness.
- *Before next:* fingerprint unchanged on saved towns, including one whose hospital fills up. Then set beds in every shipped scenario that has a hospital (today `market-town.txt`), as a separate commit, and save new reference numbers. Loading a hospital with no `beds` warns that staff can be turned away. That commit is **meant** to change results.

**A1. Money.** New `Source/Money.{h,cpp}`, and `money_settings` in the new `Shared/ApprovalSettings.{h,cpp}`. The file section comes in A2.
- Counts each household's lost and covered pay, and a fading total called `hardship`, which crime will read.
- It is made whenever approval **or** crime is on, so crime does not depend on approval. `Money::end_the_day` runs at midnight whether or not approval is on. (The scratch copy ties both to approval.)
- Tests: a shut pub costs its staff a day; a rest day, an office, a school or a key worker costs nothing; furlough 1 leaves no hardship.
- *Before next:* fingerprint unchanged.

**A2. Approval, written down only.** New `Source/Approval.{h,cpp}`, `Shared/ApprovalSettings.cpp`. Change `Simulation`, `Scenario.{h,cpp}` (section `APRV`), `Output`, `CovidSim.cpp`, `FORMAT.md`, `MODEL.md`.
- Writes `approval.csv` each day: approval, the five parts, fear, and the share who follow each rule.
- Tests: each driver moves only its own part (worry also moves fear), the right way; more visibly ill people raise fear with no government; reported cases raise it further; a part switched off never moves; `GOVT` bytes unchanged; an unmentioned town's file is unchanged; every setting survives save, load and undo.
- *Before next:* approval on with strengths 0 and `mix` 0 gives the same fingerprint as off, and failure rules 1 to 5 are checked on logged runs.

**A3. People act on it.** Change `Governance` (`keeps_to`, `may_go_to`, `may_mix`, `dress`), `Behaviour` (`may_meet`, `choose`).
- Tests: the follows test below; at `mix` 0 `keeps_to` equals `complies`; a frightened distruster stays in; today's governance tests untouched.
- *Before next:* one strength at a time at 0, 0.5 and 1, then `mix` at 0, 0.5 and 1. The mixing strength is tested with stay-at-home **not** ordered: at `mix` 0, whoever stays at home already mixes with nobody. Rules 6 and 7 pass.

**A4. Vaccine.** Change `Governance` constructor and `vaccinate`.
- Tests: at strength 0 the same people get it on the same day; a refusal uses no dose; nobody is asked twice.
- *Before next:* fingerprint unchanged at strengths 0 with doses given in the run; and changed at strength 1 in a run long enough for the vaccine to work (it takes 14 days).

**A5. The government hears.** Add `public_anger` to `situation`: a weekly poll, one week late, as 1 minus average approval. No rule uses it yet.
- *Before next:* a government that ignores it gives the same fingerprint.

**C1. Crime, counted only.** New `Source/Crime.{h,cpp}`, `Shared/CrimeSettings.{h,cpp}`, section `CRIM`. Switch: `crime.offences`.
- All eight offences, long-tailed traits, one draw per adult per day, opportunity judged once at a later eligible minute. Nobody is hurt and nothing shuts.
- **Public disorder is counted from here.** It needs only a gathering.
- Friends seen breaking rules, or in disorder, add pressure to that same offence. Both start at 0.
- Theft opportunity considers who is about: a car on a watched street, a shop with few customers. Without this, lockdown gives thieves more parked cars and no more risk.
- No offence's baseline depends on the plan, rule-breaking's included. Whether a rule is in force is **opportunity**, judged later.
- Logs true and recorded offences, **and** the chances added up, which are far less noisy. Each offence has a reporting rate, a setting labelled unsourced until it has a source.
- **Base rates.** `Tools/crime_rates.cpp` solves every base rate except rule-breaking's so that **expected recorded** crime matches the checked source, in the stated no-restrictions run.
  - That run writes down its approval, police level, reporting rates and enforcement priorities, each sourced or labelled unsourced.
  - Solved again for each varied setting, and when a later stage changes that run. **Never** between plans.
  - Rule-breaking's rate is unsourced and varied. If a source is found, its reference run has a rule in force.
- *Before next:* sources named, or their checks marked "not run"; fingerprint unchanged; under 2% slower.

**C2. Crime has effects.** Rule breaches, money loss, days without a car, injury, arson. Switches: `crime.breaches`, `crime.effects`, `crime.wariness`.
- **A rule-breaking offence is a breach for the rest of that day.** From the chosen minute to midnight the person ignores one rule that is in force and that they otherwise keep. They then catch and pass on infection by the normal contact rules.
  - Someone not following any rule in force commits no offence. They are logged as "not following".
  - Their place in the day's draw stays reserved, so their other offences do not shift.
  - Infections during breaches are logged beside true and recorded crime.
- Yesterday's breaches are cleared before `dress` runs at midnight.
- Crime losses, days off injured and work lost to arson all go into the money ledger.
- A burgled home is likelier to be picked again for some days. This boost is unsourced and varied from 0.
- `Places` needs `damaged_until` and one `shut(which, minute)` that joins it with `ordered_shut`, because the government resets `ordered_shut` every day. Every reader of `ordered_shut` must move to it.
- Injured patients are counted apart from `in_hospital`, or crime would trigger lockdown.
- Victims lose approval through `nudge`. The drift check does not cover `nudge`, so failure rules 3 and 4 are run again here.
- *Before next:* each switch off gives C1's fingerprint; reopening shops does not open a burnt one.

**C3. Police and station custody.** New `police` place type, added at the end of the list. Case capacity, fines, cells, delayed court. Switch: `crime.police`.
- Reporting rates now fall with approval. Base rates are solved again.
- Heavy enforcement when approval is low lowers it further.
- Needs lasting group ids for cells and staff teams first, because today's shared-air code mixes the room.
- *Before next:* the ruling's zero-deterrence test passes; no one is stranded over 60 days.

**C4. Prison.** Off-map place with capacity, staff through the nearest station, hospital trips, early release. Switch: `crime.prison`.
- Anyone inside must leave the outdoor grid, or they would infect people standing at the station.
- *Before next:* fixed test with 40 prisoners, one infected: spreads inside, reaches staff, headcount always adds up. Results shown with and without the 28 multiplier.

**C5. Unrest ladder, then riots.** Switch: `crime.riots`.
- The ladder is its own step. It is fed by low approval that lasts and by the public disorder counted since C1. Riots wait for it.
- *Before next:* with approval held at usual and no disorder, no riots; switch off gives C4's fingerprint.

## Sample code

Compiled in the scratch copy with g++ 13.3 unless marked "not compiled". Shortened here: `...` marks what is cut.

### 1. Same-run check (`Tools/fingerprint.cpp`)
```cpp
for (int hour = 0; hour < std::atoi(argv[3]) * 24; hour++)
{
	for (int minute = 0; minute < 60; minute++) simulation.step();
	for (auto& agent : simulation.agents)
	{
		auto [x, y] = agent->get_location();
		for (uint64_t part : { (uint64_t)x, (uint64_t)y, (uint64_t)(int64_t)agent->get_inside(), (uint64_t)agent->working_here(),
			(uint64_t)agent->get_infection_state(), ... }) add(part);
		for (double part : { agent->gives_off(), agent->takes_in(), agent->falls_ill() }) real(part); // masks and vaccine show here
		...
	}
	... // in_force: one digit for each measure, so a run where nothing was ordered shows itself
	std::printf("%d %016llx %s %u\n", hour, (unsigned long long)hash, in_force.c_str(), doses);
}
real(rng::Luck()); // the next draw, so that a run which drew one number more is caught even if nothing came of it
```
It uses only what `91fb506` has, so one file builds in both trees. The first line that differs gives the hour.

### 2. Keyed luck (`Source/Keyed.h`)
```cpp
enum class purpose : uint32_t { USUAL_APPROVAL = 1, ORDER_FOR_CHOICE = 100, CRIME = 200, CRIME_MINUTE = 201, RULE_TO_BREAK = 202 }; // never renumber
inline double luck(uint32_t seed, uint32_t person, uint32_t day, uint32_t why)
{
	uint64_t x = scatter(scatter(((uint64_t)seed << 32) | person) ^ (((uint64_t)day << 32) | why)); // splitmix64
	return (double)(x >> 11) * 0x1.0p-53;
}
```
Nothing here takes a draw from `rng` or `m_luck`.

### 3. Approval's state (`Source/Approval.h`)
```cpp
struct town_news { double visibly_ill = 0; double no_bed = 0; bool governed = true; double reported = 0; }; // reported stays 0 with no government
struct person_news { bool kept_away = false; bool someone_close_ill = false; bool no_bed_close = false; double pay_lost = 0, pay_covered = 0; };

class Approval
{
public:
	Approval(const scenario& town, const population_plan& population, const Behaviour& behaviour, unsigned int seed);
	void start_the_day(int day, const orders& yesterday, const town_news& town, const std::vector<person_news>& news);
	void nudge(size_t person, approval_part part, double amount); // from the next morning
	double of(size_t person) const;                               // the average of the five parts
	bool follows(size_t person, choice what) const;               // when it is ordered or offered
	bool unasked(size_t person, choice what) const;               // with nobody asking, out of fear
	...
	struct opinion
	{
		std::array<double, PARTS> now{}, pending{};
		double usual = 0.5;
		double fear = 0;       // how much more frightened than usual
		double days_lost = 0;  // lately, as a share of days
		std::array<uint32_t, CHOICES> place{}; // in line for each choice, the most willing first
		uint8_t follows = 0, unasked = 0;      // worked out once a day, read every minute
	};
};
```

### 4. The daily update, all five drivers
```cpp
double rise = std::max(0.0, town.visibly_ill - a_week_ago); // what anyone can see, government or none
double town_worry = m_settings.worry_seen * std::min(1.0, rise / m_settings.worry_at)
	+ m_settings.worry_cases * std::min(1.0, town.reported / m_settings.worry_at); // what a government says, on top
...
double worry = town_worry + (news[i].someone_close_ill ? m_settings.worry_close : 0);
std::array<double, PARTS> push = who.pending;
who.pending.fill(0);
double bad_day = std::max({ reversed ? m_settings.trust_reversal : 0, news[i].no_bed_close ? m_settings.trust_no_bed_close : 0, m_settings.trust_no_bed_town * town.no_bed });
if (town.governed) push[(size_t)approval_part::TRUST] += bad_day > 0 ? -bad_day : steady ? m_settings.trust_steady : 0;
push[(size_t)approval_part::WORRY] += worry;
push[(size_t)approval_part::PATIENCE] -= restricted || news[i].kept_away ? m_settings.patience_restricted : 0;
push[(size_t)approval_part::MONEY] += m_settings.money_covered * news[i].pay_covered - m_settings.money_lost * news[i].pay_lost;
push[(size_t)approval_part::FAIRNESS] -= m_settings.fairness_hit * std::max(0.0, who.days_lost - town_lost);

double approval = of(i);                                  // as they woke up, so the order of the parts does not matter
double loss = 1 + m_settings.lopsided * (0.5 - approval); // 1.5 - approval
double gain = 1 + m_settings.lopsided * (approval - 0.5); // 0.5 + approval
for (size_t part = 0; part < PARTS; part++)
{
	if (!m_settings.moves[part]) continue;
	double moved = push[part] * (push[part] < 0 ? loss : gain) + m_settings.drift * (who.usual - who.now[part]);
	who.now[part] = std::clamp(who.now[part] + moved, 0.0, 1.0);
}
who.fear = std::clamp(who.fear + worry - m_settings.drift * who.fear, 0.0, 1.0); // no loss or gain rule
```
`reported` is what the government announced, not the true count. `visibly_ill` is counted once a day at midnight and draws nothing at random. It is a **rise** that frightens the whole town; someone close being ill frightens for as long as they are. `restricted` is no-mixing or stay-at-home in force.

**Why the drift check.** If every part moves together, a gap between two people grows by `lopsided x (sum of daily pushes) / 5` a day and shrinks by `drift`. `check_approval` refuses a scenario where the first is not smaller. The defaults give 0.048 at worst against 0.05, which is close. It covers the daily pushes only, not `nudge()`. Doubling most pushes needs a larger drift; run failure rules 3 and 4 again then.

### 5. An order of people for each rule, and `mix`
```cpp
double mix = what == (size_t)choice::VACCINE ? 0 : m_settings.mix;      // the vaccine keeps the plain order
for (size_t place = 0; place < count; place++)                          // line: today's order, most careful first
{
	double luck = keyed::luck(seed, line[place], 0, (uint32_t)keyed::purpose::ORDER_FOR_CHOICE + (uint32_t)what);
	score[line[place]] = (1 - mix) * (double)place / (double)count + mix * luck;
}
... // sort by score, then count places again from 0
```
Counting again is the point: **exactly** the same number follow each rule whatever `mix` is. In 600 people, 480 followed masks and 480 no-mixing at every setting. Those doing both were 480 at `mix` 0, 407 at 0.5 and 387 at 1.

### 6. Who follows, and worry acting directly
```cpp
double frightened = count * m_settings.by_worry[what] * who.fear;
if (place < m_ordinarily[what] + count * m_settings.by_approval[what] * above_usual + frightened) who.follows |= (uint8_t)(1 << what);
if (place < frightened) who.unasked |= (uint8_t)(1 << what);
```
`m_ordinarily` is `lround(compliance x people)` for masks, mixing and home, and `lround(vaccine_uptake x people)` for the vaccine, as in `Governance` now. With both strengths and `mix` at 0 this is today's `rank < comply`.
```cpp
bool Behaviour::may_meet(size_t person) const
{
	if (m_approval != nullptr && m_approval->keeps_apart_unasked(person)) return false; //too frightened, whatever the orders are
	return m_governance == nullptr || m_governance->may_mix(person);
}
// and in choose(), beside the government's own question:
if (m_approval != nullptr && m_approval->stays_in_unasked(person) && !allowed_while_staying_in(going.type, who.went_out_on_day == today)) continue;
```
`allowed_while_staying_in` is the end of today's `may_go_to`, moved out so both use it. In `Governance`:
```cpp
bool Governance::may_mix(size_t person) const
{
	for (measure rule : { measure::NO_MIXING, measure::STAY_AT_HOME })
		if (m_orders.has(rule) && keeps_to(person, rule)) return false; // keeping to either is enough
	return true;
}
```

### 7. The follows test (`Tests/approval_tests.cpp`, passes)
```cpp
TEST("approval: the lower it is the fewer do as they are told, and nobody starts because it fell")
{
	for (double mix : { 0.0, 0.5, 1.0 })
	{
		for (choice what : { choice::MASKS, choice::NO_MIXING, choice::STAY_AT_HOME })
		{
			auto options = small_town(1, mix); // 20 people, compliance 0.65, strength 1
			auto low = after(options, -0.325, what), usual = after(options, 0, what), high = after(options, 0.225, what);
			CHECK_EQUAL(many(usual), 13);
			CHECK_EQUAL(many(low), 7);   // 13 - 20 x 0.325 is 6.5, and places 0 to 6 are below that
			CHECK_EQUAL(many(high), 18); // 13 + 20 x 0.225 is 17.5
			for (size_t i = 0; i < PEOPLE; i++) CHECK((!low[i] || usual[i]) && (!usual[i] || high[i]));
		}
	}
}
```
The changes are chosen to land on a half, so rounding cannot differ between Linux and Windows.

### 8. Vaccine link (`Governance`)
```cpp
//constructor: with approval, everyone old enough is in line, and says yes or no when their turn comes
if ((rank < accept || town.approval.on) && plan.age >= VACCINE_AGE) m_queue.push_back(i);
//vaccinate(): after the checks for dead, ill and no dose left, before the dose is used
if (m_approval != nullptr && !m_approval->follows(person, choice::VACCINE)) return true; //asked once, and that is their answer
```
The order matters. Asked before "no dose left", the whole queue would answer on the first day.

### 9. Scenario section (`Shared/Scenario.cpp`)
```cpp
void write_approval(writer& out, const scenario& town)
{
	const approval_settings& a = town.approval;
	if (a == approval_settings() && town.money == money_settings()) return; // says nothing, so the file is as it was
	out.number((uint8_t)a.on);
	out.number((uint8_t)approval_settings::PARTS); // lists say how long they are, so more can be added at the end
	for (bool moves : a.moves) out.number((uint8_t)moves);
	...
}
{ "APRV", write_approval, read_approval }, // in SECTIONS, after GOVT, whose own bytes do not change
```
Settings are read as `set approval on`, `set approval.mix 0.5`, `set approval.by_worry 0,0,1,0` (masks, mixing, home, vaccine). The scratch copy names only five; A2 must name them all.

### 10. Where the day turns (`Simulation::step`)
```cpp
take_the_mood(); //before the government speaks, so that what people think today is about yesterday
if (governance != nullptr) governance->pass_a_minute(m_minute_count, places, agents);
```
At midnight yesterday's closures still stand, so lost work is counted from `sent_home`. It must use **yesterday's** weekday for `rests_on`.

### 11. Keyed crime draw (`Crime.h`, compiled and tried alone)
```cpp
struct temptation
{
	std::array<double, OFFENCES> baseline{}; // whatever happens
	std::array<double, OFFENCES> pressed{};  // willingness x pressures x sensitivities, less what deterrence takes off
};
inline std::optional<intention> crime_today(uint32_t seed, uint32_t person, uint32_t day, const temptation& today)
{
	double luck = keyed::luck(seed, person, day, (uint32_t)keyed::purpose::CRIME);
	for (const auto* chances : { &today.baseline, &today.pressed })
		for (size_t what = 0; what < OFFENCES; what++)
		{
			double chance = std::max(0.0, (*chances)[what]);
			if (luck < chance) return intention{ (offence)what, /* keyed minute */ };
			luck -= chance;
		}
	return std::nullopt;
}
```
All the baselines come first. So a baseline intention is the same offence, person and day under every plan, and pressure only adds. In 365,000 made-up person-days, all 2,968 baseline intentions survived added pressure. Opportunity is judged later, so the offence itself can still fail.

### 12. A breach (`rule_to_break` compiled and tried alone; the rest **not compiled**)
```cpp
//in_force: ordered now. keeps: what they otherwise do as told. afraid: what they would do unasked, which an offence does not change
inline std::optional<uint8_t> rule_to_break(uint32_t seed, uint32_t person, uint32_t day, uint8_t in_force, uint8_t keeps, uint8_t afraid)
{
	uint8_t could = (uint8_t)(in_force & keeps & ~afraid);
	//whoever still stays at home mixes with nobody, so breaking the ban on mixing alone would be no breach at all
	if ((in_force & keeps) >> STAY_AT_HOME & 1) could &= (uint8_t)~(1 << NO_MIXING);
	... // none left: no offence. Otherwise one of them, by keyed luck
}
//not compiled: first thing in Governance::keeps_to, so that masks, outings and mixing all see it
if (m_crime != nullptr && m_crime->breaking(person, rule)) return false;
```
Two traps:
- `dress` runs only for people who move, so a mask breach must also call it for that person in the minute it starts.
- The offence must be judged on `keeps_to` **before** the breach, or it cancels itself.

### 13. Patient beds (`Places`, `Behaviour`)
```cpp
bool Places::building::has_room(bool as_staff) const
{
	if (beds > 0) return as_staff || inside.size() - staff_inside < beds;
	return inside.size() < (is_a_home() ? capacity + VISITORS_FIT_IN : capacity); // as before
}
bool Places::enter(size_t which, Agent& agent, bool as_staff)
{
	building& place = m_buildings[which];
	if (!place.has_room(as_staff)) return false;
	... // unchanged
}
```
And the owner's test, which passes with staff arriving first or last:
```cpp
for (int i = 0; i < 10; i++) CHECK(places.enter(hospital, *patients[i], false)); // all ten beds
CHECK(!places.enter(hospital, *patients[10], false));                            // the eleventh has no bed
for (auto& one : staff) CHECK(places.enter(hospital, *one, true));               // and all five staff get in
```
Three traps:
- `Simulation::step` swaps a person from staff to non-staff inside a hospital. With every bed taken this fails and leaves them outside. A0b tests that a nurse coming off shift, or falling ill, in a full hospital goes home and takes no bed.
- `look_around` tries four hospitals at random. Before counting someone as turned away, check that **no** hospital has room.
- People have already looked for a bed in the first minute of the new day when `take_the_mood` runs, so it must accept yesterday or today. A test caught this.

## Numbers with no source

**All of them.** Nothing below is from a study.

| Group | Default | Vary over |
|---|---|---|
| Strengths `by_approval`, `by_worry` (4 each) | 0 | 0, 0.5, 1 |
| `mix` | 0 | 0, 0.5, 1 |
| `lopsided` | 1 | 0, 0.5, 1 |
| Usual approval, spread | 0.5, 0.2 | 0.3 to 0.7; 0 to 0.3 |
| Drift back per day | 0.05 | 0.05 to 0.1; lower values need smaller pushes |
| Trust: reversal, steady, days | 0.1, 0.005, 14 | half and double |
| Trust: no bed for someone close, across the town | 0, 0 | 0, 0.05, 0.1 |
| Worry: visible rise, reported cases, at what share, someone close | 0.02, 0.02, 1% of the town, 0.03 | half and double |
| Patience, money lost, money covered, fairness | 0.01, 0.03, 0.005, 0.03 | half and double |
| Furlough, hardship fading | 0, 0.02 | 0 to 1; half and double |
| Vaccine asked once; schools go on paying | assumptions | on record only |
| Crime: rule-breaking's rate, every pressure, repeat burglary, wariness, deterrence, reporting rates (until sourced), prison air | set in C1 to C4 | from zero, as ruled |

Doubling can break the drift check. If it does, raise the drift too and say so. The council's "72% to 41%" UK approval figure is **unchecked** and is not used as a test.

## What counts as failure

Written before looking at approval in any run with an outbreak. The same-run checks did have outbreaks, but show only whether runs match, the orders and the doses. One caution: made-up news for 120 days has been tried. In the worst case (everyone's pay lost, someone ill in every circle) about a third of part-scores sat at 0 or 1. Rule 3 was written knowing that.

1. **Same run.** Any fingerprint line differs with approval off, or on with strengths 0 and `mix` 0. Stop and fix.
2. **Wrong way.** With only one part switched on, on the same news, it ends any day lower than with an upward driver's strength at 0, or higher than with a downward driver's strength at 0.
3. **Stuck.** In the reference lockdown run, more than 5% of part-scores over all person-days are at 0 or 1. Then the push sizes are wrong: halve them, record it, start again.
4. **Two resting places.** Start everyone 0.3 low and 0.3 high with the same news. If the averages are more than 0.1 apart after 120 days, the lopsided rule is running away.
5. **No recovery.** Ninety days after orders and cases end, average approval is more than 0.02 from usual.
6. **Follows.** Higher approval ever makes someone stop following, or `mix` changes how many follow at usual approval.
7. **Fear.** With approval pinned low and `by_worry` above 0 for staying at home, raising fear lowers the number who stay in, or never raises it.
8. **Slow.** More than 2% extra time in the benchmark's largest town, best of five runs.

**Reporting rules.**
- Report each day the share of people whose `fear` is at 1.
- Compare plans on at least 12 paired seeds. A difference under two standard errors, or one that changes direction across the varied values, is reported as **unclear**.
- Always show approval by part and following by rule beside infections. Never call an approval effect "estimated".
- From C2, show approval's effect three ways: through who follows (`keeps_to`) alone, through offences alone, and both.
- Show each plan with worry in approval only, acting directly only, and both.
- Crime: any offence with fewer than 100 expected events over all pooled runs is "not run" (below that, chance alone is about 10% or more). Say the town size.
- The ruling's own checks (section 14) stand unchanged.

## Known weak spots

- Infection does not record who gave it to whom. "During a breach" means the person who caught it, or an infectious person with them, was in breach. What breaches **cause** comes from runs with the switch on and off.
- Illness that stays high but stops rising frightens only those with someone close ill.
- People see the visibly ill share exactly. Deaths frighten nobody by themselves.
- The built-in rules wait 14 quiet days before easing, so they seldom reverse an order quickly. Trust needs testing with a government that flips.
- All friends count as "someone close", so in a big outbreak nearly everyone is frightened at once.
- At `mix` 1 who follows has nothing to do with being careful. That is an end to test, not a belief.
- `may_meet` stops a frightened person going to clubs, visits and shared lifts together, not one by one.
- Children have approval too, because they count in the 80% today.
