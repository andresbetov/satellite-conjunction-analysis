# Conjunction assessment only

The system predicts orbital **close approaches** and raises an **alert** for one **operator**. **Relative state** is the geometry of a **close approach** at **TCA**. We rejected a relative-navigation filter, and we rejected NASA SSCWeb magnetic conjunctions as events in this context.

## Considered options

- A relative-navigation filter for rendezvous or proximity operations, with sensors and guidance.
- One pipeline that both estimates a live relative state and screens a catalog.
- Treating SSCWeb conjunction queries as another source of alerts.

## Consequences

- There is no sensor interface, measurement update, or maneuver plan.
- Precision means how well a predicted **close approach** is known. It does not mean onboard navigation accuracy.
- A magnetospheric or geophysical tool would be a separate context with its own language.
