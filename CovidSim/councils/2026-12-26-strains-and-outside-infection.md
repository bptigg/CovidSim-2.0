# Council 5: outside infection curve and strains (26 Dec 2026)

Seven members (Sonnet), three rounds, then the owner's decisions on the open points (lines starting "Owner"). Figures
marked "owner"). Figures are assumptions unless said otherwise.

## Outside curve
- Every curve type fills one daily table of new infections. SIR with an incubation stage first; settings: R, days
  infectious, start, share already immune, dated changes to R. Waning, seasons, drawn curves and formulas later
  (formulas reuse the rules language).
- One rule for travellers, by the date they caught it. The town never changes the outside curve; rules act at gateways.
- Government sees outside figures late and under-counted. Live graph with expected infected arrivals.
- Strains compete outside (linked), by one share-still-catchable per strain and pairwise protection; cost grows with
  strains squared. It forgets who had what in which order, so it is approximate.

## Strains
- A virus class, built from today's `disease_profile`. Each strain is one of these.
- Owner: outside strains are fixed, declared in the scenario, any number. No mutation outside.
- Owner: strains mutate inside the town, and a mutation can change most properties of the virus (spread, reach,
  incubation and infectious lengths, severity and death chances, indoor and outdoor spread), each within limits.
- Owner: the mutation chance is a scenario input (no off/rare/frequent presets). Zero draws nothing.
- Mutation happens at transmission, on its own random stream. Strains with no carriers leave the working loops.
- Owner: each strain carries a hash so closeness is quick to compare. It must be a similarity signature (for example
  64 bits, a mutation flips a few, distance = bits that differ); an ordinary hash would scramble closeness.
- Protection from one strain against another falls with that distance.

## Immunity
- Owner: full for 21 days, then it declines. Owner: declared in the scenario as points (day, protection), linear
  between points. Example: (0,1) (21,1) (111,0.6) (201,0.4) (365,0.2); the last value holds. Replaces "14 days, 40%".
- Best past protection counts, never the sum.

## Order
Outside curve solver; strain history and the new immunity with one strain (changes results); symptom severity; the
single refit; returning residents; preset strains; mutation; visitors. One strain with mutation off must give
identical output to the refitted build.
