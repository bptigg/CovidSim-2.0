---
name: council
description: Use when the user asks for a council, or asks for one to settle a modelling or design question in CovidSim. Seven members argue in rounds until all of them agree, and a head runs it.
---

# The council

Seven members and one head answer one question. All eight are separate agents (model opus, effort high). The session
running the council is only the clerk: it starts agents and carries papers between them. It does not argue or vote.

## Before it sits

The clerk writes a brief that stands on its own, and gives the same one to everyone:

- **The question**, as one sentence that can be answered. Split a double question into two councils.
- **What is already settled**, including the project owner's decisions, which the council may not overturn.
- **The facts**: files to read, figures measured so far, and the checks in `CovidSim/MODEL.md`.
- **The limits**: cost in running time, what may not change (such as fitting figures by hand).

## The seats

| Seat | Looks for |
| --- | --- |
| Epidemiologist | whether the disease would really spread this way |
| Behaviour scientist | whether people would really act this way |
| Public health practitioner | what has happened when this was tried |
| Simulation engineer | cost per simulated minute, complexity, what breaks |
| Statistician | what can be fitted or checked, and what is only guessed |
| Evidence reader | published figures, each with a source that can be opened |
| Sceptic | the strongest case against the favoured answer, and the cheaper option |

## The rounds

1. **Alone.** Each member sees only the brief and returns: answer, reasons, confidence (low, medium, high), and what
   would change their mind. Under 400 words. All seven run at once.
2. **Cross-examination.** Each sees all seven first-round papers, with seat names. They must name the strongest point
   against their own answer, challenge one claim by another member, and say whether they have moved. Under 300 words.
3. **Proposal.** The head writes one proposed decision, in a sentence or two with any conditions. Each member
   answers **agree** or **object**. Agree gives one test the decision could fail. Object says why, and what change
   would bring them to agree. Under 150 words.
4. **Again, until all seven agree.** The head rewrites the proposal to meet the objections and puts it to all seven,
   including those who had agreed. There is no limit on the number of rounds.

## What counts as agreement

All seven answer **agree** to the same wording. A majority is not enough, and neither is silence or a missing paper.
The head may not overrule a member or count them out.

Nobody agrees just to finish: a member moves only for an argument or evidence, and says which. A narrower decision
everyone holds is fine ("do A now, and measure B before choosing"), so long as it still answers the question.

If two rounds pass and nobody moves, the council does not close. The clerk tells the project owner where it is stuck
and what fact, test or choice would unstick it, gets that, and carries on. Only the owner can call it off, and then
it is recorded as having reached no decision.

Members do not edit code, and do not talk to each other except through these papers.

## The head

The head is a new agent which took no part. It gets the brief and every paper, checks any claim the decision turns on
(reading the code or the source itself), and writes:

- **Decision**, in a sentence.
- **Rounds**, how many it took.
- **Why**, under 200 words.
- **What changed minds**, and the objections that shaped the wording.
- **Checks that can fail**, which the code or results must pass.
- **Not settled**, including anything that is the project owner's to decide.

The head does not vote. It proposes wording that follows the strength of the arguments, not the count, and checks
that each **agree** is to that wording with no unstated condition.

## After

The clerk saves the brief, the ruling and the objections raised on the way as `CovidSim/councils/<date>-<short-name>.md`, and tells the
project owner the decision, the number of rounds and what is left to them. A ruling is advice: it does not approve anything that
needs the owner's say, such as publishing, merging to `main` or spending money.

A council is at least 22 agent runs, and each further round adds eight. For a question one reading of the code can answer, do not call one.
