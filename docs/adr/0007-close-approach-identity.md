# Close approach identity follows a clamped fraction of the primary period

A **close approach** keeps its identity across **element set** and **reference ephemeris** updates while the **primary**, the **secondary**, and the direction stay the same, and the new **TCA** lies within one-quarter of the primary's orbital period of the previous **TCA**. The period is the mean motion of the **element set** being propagated. The allowance is at least 20 minutes and at most 6 hours. A larger jump is a new close approach. An update that keeps the identity replaces the miss distances in place.

## Considered options

- A fixed 20-minute gate, as some LEO operators use for CDMs. A slow GEO encounter then becomes several close approaches.
- The primary's revolution counted from its ascending node. The node is unstable for equatorial orbits, which includes GEO.
- A new close approach on every **element set**, so the **operator** sees a new **alert** for the same encounter.

## Consequences

- Two primaries that pass each other keep two identities, and each updates on its own.
- The same pair on the next LEO revolution is a new close approach, because a quarter of a 90-minute period is below the gap between revolutions.
- Association with a public report has to use this same allowance. Column order in that report is not an identity.
- Roots found in the same **screening run** are not merged by this allowance. Across runs the match is one-to-one, nearest **TCA** inside the allowance.
