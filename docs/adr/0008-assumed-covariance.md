# Covariance is an assumed independent RIC sum

Each object carries an **assumed covariance**: a diagonal position covariance in radial, in-track, and cross-track at **TCA**. The two are independent and are summed, after rotation into the **encounter frame**, to make the **combined covariance**. There is no velocity covariance and no correlation between objects. Nothing here is estimated from observations.

An object propagated from an **element set** uses σ_R = 0.5 km, σ_C = 0.5 km, and σ_I = 1 km + 2 km for each day of **element-set age**. An object represented by a **reference ephemeris** uses 0.1 km, 0.3 km, and 0.1 km, with no age growth. Replacing one object's covariance must not change how the sum is formed.

## Considered options

- A single fixed covariance for every object, ignoring **element-set age** and ignoring the **reference ephemeris**.
- A 6×6 covariance with velocity and position-velocity correlation.
- Alfano's maximum-probability scaling as the only uncertainty model. That reports an upper bound, not the uncertainty we assumed.
- Waiting for a measured covariance. The public feeds do not include one.

## Consequences

- The in-track uncertainty of a week-old **element set** is 15 km. The **screening gate** of 50 km still covers that growth; a much larger age would not.
- A **reference miss distance** is sharper because the primary's contribution shrinks, and the **secondary**'s **element set** still dominates the sum.
- Collision probability reads this covariance. For a short-term encounter that probability is Chan's two-dimensional value, and it does not raise an **alert**.
