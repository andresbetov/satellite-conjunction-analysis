# Reference miss distance is authoritative

Screening propagates every object from its latest public **element set** with SGP4 or SDP4. That propagation supplies the **catalog miss distance**, which admits a pair through a padded gate and which is the figure compared with SOCRATES. A **reference ephemeris** is NASA Horizons, fetched only for **primaries** and cached. When the cache covers **TCA**, the **reference miss distance** (Horizons on the primary, element set on the secondary) becomes the **authoritative miss distance**, and the catalog figure is kept beside it. When the cache does not cover **TCA**, the catalog miss distance stays authoritative and the gap is visible. The **operator**'s threshold reads the authoritative value.

## Considered options

- Element sets for both objects, with Horizons used only as an offline residual that never changes an **alert**.
- Horizons as the primary's only state, including during **screening**.
- Fetching Horizons for secondaries on the hot path.

## Consequences

- The two miss distances can disagree by kilometers. The **alert** follows the authoritative one.
- The **screening gate** is the greater of 50 km and the **operator**'s miss-distance threshold, so a reference correction does not create a false dismissal. The default threshold is 5 km of **authoritative miss distance**. An **element set** that says the object has decayed, or will decay before **TCA**, is not screened.
- SOCRATES comparisons use the **catalog miss distance** only.
- Horizons and SGP4 states are different frames. Differencing them requires a conversion that is not chosen yet.
- A secondary is never requested from Horizons on the hot path.
