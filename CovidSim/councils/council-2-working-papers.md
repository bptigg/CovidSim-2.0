# Council 2: judgement and body stress (NOT finished: rounds 1-2 done, no agreed proposal yet)

---
# Council 2 brief: judgement and body stress

## Question
How should CovidSim-2.0 model impaired judgement and body stress? Refine the owner's idea, add detail and science, and
agree on one design: what each measure is, what raises and lowers it (and how fast), what it changes, with which figures
and sources, what is only assumed, how it is calibrated and tested, its cost, and the order to build it.

## The owner's words (settled)
- "a reduction in judgment should also affect one's ability to judge life in general not just tardiness and can relate to
  judgment if ill."
- "Alcohol should also add other effects, e.g. we should have a body stress measure which will affect infection risk,
  and how a person recovers and so on"
- "Put it to the council to refine and add more details and science to it"

## Context
- Code: /home/claude/covidsim-2.0 (stage-7 base; read only, no edits, branch switches, full builds or test runs).
  Behaviour.*, Infection.* (takes_in, gives_off, decide_outcome, hospital and death chance by age), Agent.h, MODEL.md.
- The first council's ruling (options for lateness, including pubs clouding judgement) is in
  /home/claude/council/proposal2.md. The owner has not chosen an option yet.
- Governance work (lockdown compliance, masks, vaccination) and cars (lifts, so possibly drink-driving) are being built.
- The disease scale is fitted to a 30% household attack rate; death and hospital chances are by age band. An average
  person should not silently become more or less at risk. Simulated people include thousands; cost per minute matters.
- Every figure without a source must be labelled an assumption. No fitting disease figures by hand.

## Owner's addition during round 1 (their words)
"Because like stress also increases the ability for your symptoms to be worse and stuff like that and stress is not
always from a bad place but can be from physical activities and stuff"
So: body stress affects symptom severity too, and has good sources (exercise) as well as bad. Check what the evidence
says about moderate exercise against hard or prolonged effort, short-term strain against long-term fitness.

## Owner, during round 2 (their words)
"everything we have discussed build it in this session, the severity of symptoms does not need to be built now but we should be aware that it would be"
So the design must leave room for symptom severity but not include building it.

---
# Council 2, round 1 papers (condensed by the clerk)

Common ground (all or nearly all): keep judgement (hours) apart from body strain (days); alcohol adults only, about 19%
do not drink, clears 0.010-0.025 g/dL an hour; fitness as a third slow measure (proposed by sceptic, epidemiologist,
public health, engineer, behaviour, statistician, evidence); exercise harm from hard effort disputed; COVID evidence for
stress changing infection is weak (mostly cold-virus studies); multipliers centred on 1 within each age band against a
disease-free reference, never re-centred live; switches, so that off reproduces today exactly; order: judgement first.

Where they differ or add:
- Catching it, range: epidemiologist and statistician takes_in 0.77-1.3 (Cohen 1991, converted); evidence 0.85-1.25;
  engineer cap 0.8-1.5; behaviour 0.9-1.1; public health OFF by default for strain (fitness at most 11%); sceptic 1.1,
  settable to zero.
- Hospital/death: epidemiologist 0.87-1.15; evidence 0.7-1.5; sceptic 1.25; behaviour severity 0.7-1.5.
- Public health: add a symptom grade (none, mild, moderate, severe) drawn once; apply stress to severity only and let
  hospital and death follow, so it is not counted twice.
- Engineer: recovery_time is also the infectious period, so add a separate symptom length; centre severity on those
  infected, not on everyone; keeping apart is decided at midnight, move it to waking; tiredness saturates after 16 h.
- Behaviour: judgement weakens restraint and scales existing traits; about half of ill people already work, so illness
  must not add more; hangover.
- Statistician: fix severity when someone falls ill, or illness raises strain which worsens illness in a loop; drink does
  not make people simply reckless; test multipliers directly, not attack rates.
- Sceptic: judgement should also dull noticing one's own illness; no extra drunk-closeness bonus.
- Severity can reduce spread (worse symptoms keep people home).
- Evidence: long stressors (a month or more) matter, short ones not significantly.

---
# Council 2, round 2 (condensed). Behaviour, statistician and evidence papers are in r2-*.md

## Engineer
Draw severity once, from strain BEFORE infection (no loop). decide_outcome draws death for everyone infected, not only hospital cases: if only severe cases could die, a bed shortage gets much deadlier (over-65s no beds ~6.5% -> 11%). Keep death's separate draw, no second strain multiplier. Everyone infected now feels ill; a 'none' grade changes R0, needs own switch. Catching: 0.85-1.25, centred on 1 by age, on by default, lasting strain only. Order: judgement+decide on waking; grades+symptom length (strain off); strain on severity; on catching; fitness.

## Public health
Catching 0.9-1.1 assumption, settable to 0; only strain of about a month or more; 0.77-1.3 as sensitivity; fitness+strain inside the range. Grades none/mild/moderate/severe drawn once at onset; hospital and death follow; centred on the infected, age-band totals unchanged; symptom length separate from infectious period. Order: judgement; neutral grades; strain+fitness recorded only; on severity; on catching.

## Epidemiologist
Same group's 1998 study: stress >= 1 month raised colds (OR 2.2, 1.08-4.34), attributed to illness not infection (99% without antibodies infected, so could hardly detect). Catching 0.9-1.1, on by default, labelled assumption; off and 0.77-1.3 as sensitivity; fitness inside range. Grades drawn once at infection; own switch for 'none'. Order: judgement incl. noticing own illness; neutral grades; record strain+fitness; strain->symptoms; strain->infection; one refit.

## Sceptic
Cohen 1991: infection rose ~74% to 90% with stress, no reliable link to colds among infected (counts against severity-only). 0.77-1.3 compares extreme groups, deliberate inoculation, index included a year of life events. Catching 0.88-1.14 (half Cohen on log scale, halving assumed), month-scale strain only; report runs at none and 0.77-1.3. Grades once, fixed; age-band hospital/death totals unchanged; own switch and refit. Order: judgement; record; grades+symptom length; strain->severity; catching.

---
# Evidence reader, council 2, round 2

**Moved:** yes. I accept symptom grades, a narrower range for catching it, and no separate multipliers on hospital and death.

**Catching it:** 0.9-1.1, own switch, settable to zero, on by default because the owner asked for it. Fitness side: RR 0.89 for COVID
(observational). Strain side: an assumption. Cold-virus studies disagree: Cohen 1991 found more infection, Prather 2015
found more colds but not more infection.

**Symptom grades:** none, mild, moderate, severe. Drawn once at infection, using strain at that moment, so there is no
loop. Strain shifts severity 0.75-1.3 (assumption, sized to the activity and death gap, RR 0.57). Hospital and death follow
from the grade, keeping each age band's present chances exactly. Centre on those infected. Symptom length is separate from
the infectious period.

**Build order**
1. Alcohol and judgement, including noticing one's own illness; hangover as tiredness.
2. Grades with no strain effect, reproducing today's totals.
3. Strain and fitness, acting on severity.
4. Strain on catching it.

**Against:** 0.77-1.3 for catching it (one cold study, converted), and any drunk-closeness bonus (about 9 cm in half an
hour, strangers only).

**Weakest point:** severity sizes rest on observational or self-reported studies.

---
# Behaviour scientist, council 2, round 2

**Moved on all three points.**

- **Catching it:** 0.85-1.25 as outer limits, most people near 1, adjustable down to zero, labelled weak evidence.
  My earlier 0.9-1.1 was my own assumption and too small to notice.
- **Symptom grades:** yes, four (none, mild, moderate, severe), fixed once when someone falls ill. Hospital and death
  follow from the grade, with no second multiplier.
  - Grades change who stays home, but ill work attendance stays near half.
  - "None" means they don't know they are ill. Everyone infected feels ill today, so this raises spread and needs its
    own switch and refit.
- **Build order**, when the owner wants it:
  1. Alcohol and judgement, with ill people's decisions moved to waking.
  2. Symptom grades, strain off.
  3. Strain and fitness, acting on severity.
  4. Catching it.

**Challenge:** 0.77-1.3 converts a nose-drop experiment into everyday risk per minute. The sleep trial I read found no
link with infection itself. I could not open Cohen 1991, so I question the conversion, not its data.

**I support:** a separate symptom length; no drunk-closeness bonus; drink, not illness, dulls noticing symptoms.

**Confidence:** high on order and grades, low on the catching range.

---
# Statistician, council 2, round 2 position

**Catching it:** default 0.88-1.14 (half my earlier range on a log scale; the halving is an assumption). 0.77-1.3 is the
sensitivity limit, and zero is allowed. Only strain lasting about a month counts. The evidence is cold viruses, not COVID.

**Not "severity only":** in Cohen 1991 stress was linked to infection; among those infected, its link to becoming ill was
not reliable (P = 0.24). Keep both links, small and switchable.

**Symptom grades:** yes, drawn once when illness starts.
- Strain and fitness shift the grade; hospital and death follow from it, with no second multiplier.
- Grades must multiply back to today's age-band figures.
- Centre on those infected: weight by infection risk in the disease-free reference, then freeze.
- "No symptoms" has its own switch, because it changes isolation and spread even with strain off.
- Symptom length is separate from infectious length.

**Build order (later, when the owner wants it):**
1. Switches; keeping-apart decision moved to waking
2. Judgement and alcohol
3. Strain and fitness, recorded only
4. Symptom grades, strain neutral
5. Strain and fitness to grade
6. Strain to infection

**Confidence:** order and centring high; grades medium; ranges low.
