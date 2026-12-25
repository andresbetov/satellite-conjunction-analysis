# Screening does not skip a catalog dip inside the gate

**Screening** is complete for catalog trajectories in the **encounter frame**. If the **catalog miss distance** is inside the **screening gate**, the pair is admitted. A uniform sample coarser than the time the two objects take to cross the gate is not, by itself, a screen. At a relative speed of 15 km/s that crossing lasts only a few seconds, so a one-minute grid steps over it. Pairs a coarse test cannot prove are outside the gate are resolved at a root of relative position · relative velocity = 0, and the range at that root is the **catalog miss distance**. A root outside the gate is not a **close approach**. The **reference miss distance** is computed only for admitted pairs.

## Considered options

- A fixed one-minute sample of every pair, which is cheap and misses fast encounters.
- A uniform one-second propagation of the whole **catalog** for seven days.
- Completeness for the **reference miss distance** as well, which would require Horizons for every **secondary**.

## Consequences

- The coarse test may admit extra pairs. The root drops those whose range is outside the gate.
- CPU cost follows the coarse test, not a blind fine grid.
- Each root inside the **screening window** whose range is within the gate is its own **close approach**. The deepest minimum of the week is not the only result.
