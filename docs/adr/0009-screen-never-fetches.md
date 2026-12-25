# A screening run never fetches

A **screening run** reads a frozen local snapshot of **element sets** and **reference ephemerides**. It does not call CelesTrak or Horizons. At most one run executes at a time. The next run starts at least 60 seconds after the previous start, or as soon as the previous run finishes if that run took longer. Fetches update the snapshot between runs.

Horizons requests are serial: one in flight, at most one per minute. A table is due when it is missing, when its request time is older than 12 hours, or when an admitted **close approach** of that **primary** has a **TCA** the table does not cover. It is not due merely because the far end of the **screening window** has passed the last sample. A **primary** with no admitted **close approach** is due only when it has no table or the table is older than 12 hours, and it waits behind a primary with an uncovered **TCA**. A failed catalog fetch keeps the last **element sets**. A failed Horizons fetch leaves the **catalog miss distance** authoritative. A primary with neither source produces no **close approaches**.

## Considered options

- Fetch a missing **reference ephemeris** in the middle of a run so the **authoritative miss distance** is always the reference figure.
- Overlap runs, one per **primary**, and accept a changing snapshot.
- A fixed real-time budget that aborts a run at 60 seconds.

## Consequences

- End-to-end latency is the fetch cadence plus at most one run. Jitter is the overrun of that run, not a network stall inside it.
- The 60-second floor is a politeness and pacing limit, not a claim that a full catalog search finishes in 60 seconds.
- Propagation inside one run may be parallel. The snapshot is immutable, and the admitted set does not depend on evaluation order. The one-run rule is what keeps jitter off the network.
- Horizons has no client-visible quota. The one-per-minute cap is our limit, not a published contract.
- The catalog file is refreshed every two hours, and on startup when it is missing or older than that.
- When several **primaries** are due a Horizons request, a primary with an admitted **close approach** is fetched before one without. Within each group the oldest table is first, and a missing table is the oldest.
