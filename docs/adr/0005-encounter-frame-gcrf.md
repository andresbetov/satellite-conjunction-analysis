# Encounter geometry is computed in GCRF

**Catalog miss distance**, **reference miss distance**, and **relative state** are computed in GCRF. SGP4 and SDP4 states are converted from TEME to GCRF before they enter **screening**. The **reference ephemeris** is requested in ICRF and treated as GCRF. A TEME vector is never subtracted from a Horizons vector.

## Considered options

- Leave both states in TEME and ask Horizons for a TEME-like frame. Horizons does not emit TEME.
- Compute the miss distance in ITRF. The **relative state** then includes Earth rotation, and the **TCA** search follows a rotating frame.
- Apply a full IAU 2006/2000A reduction between ICRF and GCRF on every sample.

## Consequences

- Treating ICRF as GCRF leaves a milliarcsecond-level difference. That is negligible beside catalog errors of kilometers and beside the 100 m reference uncertainty.
- Any later numerical propagator has to emit GCRF or be converted before it can replace an **element set** in the miss-distance calculation.
