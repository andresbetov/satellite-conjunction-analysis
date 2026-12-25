# Alert priority ignores the maximum collision probability

**Alert priority** is **critical** or **watch**. An **alert** is critical when the **authoritative miss distance** is at most 1 km, or the **assumed collision probability** is at least 10⁻⁴. Every other alert is watch. A long-term encounter has no probability, so it is critical only by the 1 km rule. Order is critical before watch, then smaller authoritative miss distance, then higher assumed collision probability. The **maximum collision probability** does not change priority.

## Considered options

- Rank by the maximum collision probability, which is the SOCRATES sort and is a comparison field here.
- Treat a missing probability as more urgent than any computed one, which would make slow encounters dominate the list.
- A single unranked list of alerts.

## Consequences

- A 3 km long-term encounter stays watch. A 3 km short-term encounter with assumed probability 2×10⁻⁴ is critical.
- The 1 km and 10⁻⁴ cuts are the current ranks. The decision that is hard to reverse is which probability is allowed to promote an alert.
