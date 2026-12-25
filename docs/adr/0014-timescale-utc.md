# Times are UTC

**TCA**, **element-set** epochs, and **reference ephemeris** samples are UTC. A Horizons tag in TDB or TT is converted at the boundary. That offset does not enter the miss-distance calculation.

## Considered options

- Leave Horizons in its default TDB and treat **element set** epochs as if they were the same scale.
- Convert the catalog into TDB and run the whole screen there.

## Consequences

- A leap second left unconverted is about 37 seconds. At LEO relative speed that is a few hundred meters, larger than the 0.1 km reference uncertainty.
- **Element-set age** is a difference of two UTC instants.
