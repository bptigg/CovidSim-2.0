# Council 10: fares inside the route search (26 December 2026)

Owner: "I think we should add fare as a heuristic." Seven members, all Sonnet. All seven agreed.
A true heuristic only speeds a search, so fares are part of the cost. Sizes are estimates. Nothing is built.

## The search
- Dijkstra over (junction, daily charges already paid). The first charged road of an unpaid zone adds its price and marks it paid. A daily charge counts exactly once, in one search. Tolls add on every crossing.
- Paid today or exempt: start already marked. At most 4 daily charges (16 layers at worst; layers only for unpaid zones that are active).
- Charges on the part-stretches at a trip's two ends are added once when the route is asked for; rows are then read with those marked paid. Stretches are split at zone edges.

## Cost
- Time + money / value of time, in whole numbers (whole-number route costs come first), one rounding rule. Ties: cost, minutes, node, paid marks.
- Three fixed money bands from the person's money; no random draws. Cannot afford: those roads are barred, with no straight-line fallback.
- Cost steers the route. Real minutes drive movement and leaving on time. The true price is charged and used to choose between car, bus and walking.

## Transit
- Fare weights inside the transit search: rail base fare once (a paid mark), zone steps on rides, flat bus fare on boarding.
- Towns with fares use the graph where one ride is one step; towns without are unchanged.
- Options, including bus only and fewest zones, are priced with the true tariff.

## Cache
- Key: user, costs, prices, band, unpaid zones, origin, in the same 256 MB. No charges, walkers and zero prices share one time-only set.
- A price change now retires charged rows. Count misses, including the extra searches while following a route into a zone.

## Later
A real A* heuristic (straight-line time) for one-off searches.

## Order and tests
Whole-number costs; minutes kept apart from money; charge records; one car zone; measure cache misses; more zones, tolls, discounts, hours; transit; district overlay (per-band shortcuts in charged districts only).
Brute force over all paths; inside, through, out-and-back, paid today, two zones; no charges gives identical output; a higher price never draws more through traffic; tiny cache; Linux equals Windows.

## Owner, 14:34 26 Dec
Zones affect different travel differently: ULEZ and congestion charges hit cars, not public transport. That is set in the editor, not decided by route finding. Each zone states which travel and vehicle types it applies to, its price, hours and discounts; route finding only reads them.
