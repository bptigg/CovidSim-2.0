# Council 9: fares and zone charges in route finding (26 December 2026)

> Route finding here is replaced by Council 10 (2026-12-26-fares-in-the-search.md). Charge records, knowledge and choice rules stand.

Seven members, all Sonnet. All seven agreed. Replaces the Council 8 line "route finding knows nothing about money":
it still adds no money to road costs, but it can avoid charged zones. Sizes are estimates. Nothing is built.

## Charges
- One record, saved in the scenario: stable id, painted zone or picked roads, price, hours, vehicle classes, resident discount.
- Basis: once a day for driving inside (ULEZ, congestion charge), or per crossing for a toll road. Entry-only charges later.
- Transit fares are zonal by stop; buses flat.
- At most 4 different car charges. The editor and the rules language refuse a fifth and highlight charged stretches.

## Route finding
- Dijkstra works on time only and takes a mask of zones to avoid. Search freely; for each charge the route would cost this person, search again avoiding it, and repeat (16 searches at worst). Exempt or already paid charges are never avoided.
- Exact for once-a-day charges, as long as paying more never costs less. Per-crossing tolls are approximate.
- Transit also proposes bus-only and fewest-fare-zones journeys, counting zones passed through, so a slower, cheaper trip can be chosen.
- Avoiding never falls back to a straight line: no road way means no car option. A trip starting or ending inside a zone cannot avoid it.

## Choosing
- Money is added in the journey-choice step with a fixed value of time per person (no new random draws). Cars weigh out and back together.
- The chosen journey keeps its mask so the driver follows it.
- Each person has "paid today" marks kept apart from the 16 memories. Prices live in the last-heard snapshot: an unheard charge does not deter, and the true price is charged.
- Hours are judged when leaving.

## Cost
- Cached rows are keyed by user, costs, mask and origin inside the same 256 MB; misses are counted. Price changes drop no rows. Outline edits change the row key. A charge bit is never reused within a run; if they run out, the new charge is refused and counted.

## Known limit
- Running cost by distance only prices the options offered, so a slower, shorter drive can be missed.

## Order and tests
Charge records and saving; avoid mask; one daily car zone and the choice step; several charges, discounts, hours; transit fares; district overlay.
No charges gives identical output. Brute force over (junction, charges paid) on small towns must pick the same journey. Also: start, end and through a zone; overlaps; charged once a day; midnight and hour edges; a higher price never switches someone from avoiding to paying; tiny cache gives the same answers.

## Owner, 14:30 26 Dec (changes "Route finding" above)
"I think we should add fare as a heuristic." Read as: fares and charges are weighed inside the search, not only afterwards.
Head's proposal, not yet checked by the council:
- Road cost = time + money / value of time, with three money-sensitivity bands so route tables stay shared.
- A daily zone charge is split: half on entering, half on leaving. Costs stay the same both ways; passing through or an out-and-back trip adds up to the full charge.
- Paid today or exempt: the zone costs nothing extra.
- Approximate: several trips a day can count a daily charge more than once.
