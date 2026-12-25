# Validation does not touch the assessment store

A **validation run** reads **element sets**, an optional **reference ephemeris**, a public report, and a clock supplied for that run. It does not read or write the **assessment store** and it records no **alert transition**. While it executes, the live loop does not start a **screening run**.

## Considered options

- Freeze the live **assessment store** and screen it at a historical clock. That clock would move live identities.
- Run validation in a second process against the same store.
- Let validation append alert transitions into the live **alert list**.

## Consequences

- A past public file can be checked without changing what the **operator** is watching.
- The live loop pauses screening for the duration of the run. Fetches are unchanged: a **screening run** still never fetches, and validation does not fetch into the store.
