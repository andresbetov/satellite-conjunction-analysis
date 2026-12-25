# Operator configuration stays outside the assessment store

The **operator configuration** is a file naming the **primaries**, the miss-distance threshold, and any **hard-body radius** overrides. The process reads it at startup and between live **screening runs**. A change takes effect on the next live run. The file is not part of the **assessment store**. A **validation run** uses only the inputs supplied for that run, and a missing radius there is the 10 m default. A missing or empty watch list publishes an empty **alert list** and requests no **reference ephemeris**.

## Considered options

- Store the watch list and the threshold in the **assessment store**. A **validation run** that must not touch the store would then disagree about which objects are **primaries**, or a restart would have to invent a watch list.
- Pass the watch list only on the command line. A long list of **catalog numbers** and per-object radii does not fit there cleanly.
- Read the file on every propagated sample. The run would no longer see a frozen configuration.

## Consequences

- Computed state and the **operator**'s input have different lifetimes. Restart reloads both.
- Validation stays reproducible from the files it was given, including an explicit radius when the 10 m default is wrong.
