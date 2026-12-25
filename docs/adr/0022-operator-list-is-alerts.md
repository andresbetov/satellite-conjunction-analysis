# The operator list is the current alerts

After each live **screening run** the process publishes the **alert list** in **alert priority** order and an **alert transition** when an **alert** begins, ends, or changes priority. A **close approach** inside the **screening gate** but outside the threshold stays in the **assessment store** and off the list. The **run summary** is published with the list. There is no graphical interface.

The store is written before transitions are emitted. A transition is the difference between the new alerts and the alerts already in the store, so a crash after the write does not begin the same **alert** twice on the next start.

## Considered options

- Publish every admitted **close approach**, including those outside the threshold.
- A graphical console as the operator's only view.
- Emit transitions before the store is durable.

## Consequences

- The **operator** lowers the threshold to see a farther **close approach**. The store already holds it.
- Gate-only close approaches still drive the Horizons queue.
- Metrics in the **run summary** are counters and ages, not a second alerting product.
