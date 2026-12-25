# One single-tenant ground process

One long-running ground process watches the **operator**'s **primaries** and raises **alerts**. There is a single **operator**: no accounts, and no sharing of the watch list between parties. Network limits, caching, logging, and metrics belong to this process.

## Considered options

- A library embedded in another program.
- Onboard flight software.
- A multi-tenant space-situational-awareness service.

## Consequences

- Configuration is the **primaries** and the thresholds, not a user account.
- The process is ground software with a clock and a network. It is the only place that remembers the last **alert**.
