# A reference table is due when a TCA is uncovered

A **reference ephemeris** covers a **TCA** when that **TCA** lies on the closed span from its first sample through its last sample. The table is due when it is missing, when its request time is older than 12 hours, or when an admitted **close approach** of that **primary** has a **TCA** the table does not cover. It is not due because the far end of the **screening window** has slid past the last sample. A **primary** with no admitted **close approach** is due only when it has no table or the table is older than 12 hours, and that request waits behind a primary with an uncovered **TCA**.

## Considered options

- Treat any slide of the **screening window** past the last sample as a miss, which requests Horizons every minute for every active **primary**.
- Refresh only on the 12-hour age, and leave a newly admitted **TCA** past the last sample on the **catalog miss distance** until that age expires.
- Build a table longer than seven days so the slide never matters. The extra samples are unused until a **TCA** exists there.

## Consequences

- The one-per-minute cap stays available for primaries whose admitted **TCAs** are actually uncovered.
- A **TCA** near now + 7 days can be authoritative on the catalog figure until the next due refresh.
- A failed lookup of a Horizons target is a failed fetch: the **catalog miss distance** stays authoritative.
