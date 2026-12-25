# A restart keeps close approach identity

The **assessment store** holds the latest **element sets**, **reference ephemerides**, and live **close approaches**, including identity, last **TCA**, miss distances, probabilities, **alert**, and **alert priority**. Startup loads the store and can **screen** before any fetch. A restart does not mint a new **close approach identity** and does not begin an **alert** that was already present. An empty store means the first **screening run** creates the identities.

## Considered options

- A stateless process. Every restart would see a new identity and begin the **alert** again.
- Persist only **element sets**, and recompute identity from scratch after each start.
- A shared database for several operators. This system has one **operator** and one process.

## Consequences

- The store is local to the process. It is the source of the snapshot a **screening run** freezes.
- Identity, **alert** beginnings, and **alert priority** survive a crash only if the store was written after the run that produced them.
