# The reference ephemeris is a vector table

A **primary**'s **reference ephemeris** is one geocentric Horizons VECTORS table in ICRF, in kilometers and kilometers per second, covering the **screening window** at a 60-second step. Position at **TCA** is Hermite interpolation of position and velocity. There is no local force-model propagator. A table that does not cover **TCA** produces no **reference miss distance**.

## Considered options

- One Horizons state, then a local numerical integrator. That is a second dynamical model, which this system does not operate.
- A table coarse enough that interpolation error exceeds the 0.1 km reference uncertainty.
- A 1-second table. The 60-second Hermite table is already finer than that uncertainty for Earth-orbit speeds.

## Consequences

- One Horizons request carries the whole window for one **primary**, on the order of ten thousand samples.
- Interpolation stays in the **encounter frame** after ICRF is accepted as GCRF.
- Replacing the table with a propagator later means re-deciding what the **reference miss distance** means.
