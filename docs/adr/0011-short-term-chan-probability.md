# Short-term Chan probability does not raise the alert

Each object has a **hard-body radius**, a sphere of default 10 m, which the **operator** may override by **catalog number**. Radar cross-section is not a radius. The **combined hard-body radius** is the sum. **Dwell time** is the **combined covariance**'s 1-σ along the relative velocity, divided by relative speed.

When dwell time is at most 60 seconds, the **close approach** carries an **assumed collision probability** from Chan's two-dimensional method in the encounter plane, using the **combined covariance** and the combined radius, and a **maximum collision probability** from Alfano's scaling at the fixed shape 1 : 3 : 1 in radial, in-track, and cross-track, with that same radius. When dwell time is longer, or relative speed is zero, both probabilities are absent. The **alert** opens and closes only on **authoritative miss distance**.

## Considered options

- Alfano's maximum probability as the only risk number and as the alert gate, which is what SOCRATES publishes.
- A two-dimensional probability for every encounter, including slow GEO drift, where the straight-line assumption fails.
- A radius inferred from radar cross-section.
- A probability threshold that also opens the alert.

## Consequences

- A large vehicle left at the default, such as the ISS, is treated as a 10 m sphere until the **operator** sets a radius.
- The maximum probability will not equal a SOCRATES value when the radii differ. It is a comparison field.
- A long-term encounter can still alert on miss distance, and it shows no probability rather than a fabricated zero.
