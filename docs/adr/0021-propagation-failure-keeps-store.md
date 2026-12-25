# A propagation failure does not clear a stored close approach

If either object cannot be propagated across the interval the root search needs, that pair is omitted from the **screening run** and the omission is counted. A **close approach** already in the **assessment store** for that pair stays, including its **alert**. The run records that the identity was not refreshed. Decay reported by the **element set** still removes the object: the stored **close approach** is dropped and an **alert** on it ends.

## Considered options

- End the **alert** on any propagation failure. A single bad sample would clear a real encounter.
- Drop the stored **close approach** and admit nothing. The next successful run would begin the **alert** again.
- Treat decay the same as a propagator error and leave a decayed object alerting.

## Consequences

- A stuck propagator leaves the last good geometry in place, and **element-set age** continues to grow.
- Decay is the path that removes an identity. Propagator failure is the path that freezes one.
