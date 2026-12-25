# The catalog feed is OMM, and supplemental elements win

An **element set** is a CelesTrak OMM general-perturbations record. Catalog numbers above 99999, which have been issued since 2026-07-11, have no TLE form, so a TLE feed would drop every newly catalogued **secondary**. When CelesTrak publishes a supplemental set for an object, that set is the one propagated; otherwise the standard GP is used. The class is kept on the **element set** and is visible on the **close approach**. A TLE may be loaded only as a legacy fixture for an old object. It is never the catalog feed.

## Considered options

- TLE as the only catalog feed.
- Always propagate the standard 18 SDS GP, so more **catalog miss distances** line up with SOCRATES rows that did not use the supplemental set.
- Propagate both classes and keep two close approaches.

## Consequences

- A SOCRATES row built from the other class will disagree. The recorded class makes that disagreement visible.
- Deep-space element sets are propagated with SDP4. All others use SGP4. The record's own classification decides.
- **Catalog number** storage has to accept values above 99999.
