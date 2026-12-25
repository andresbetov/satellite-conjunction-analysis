# An alert is the current state of a close approach

An **alert** is present while a **close approach identity** has its **authoritative miss distance** within the **operator**'s threshold and its **TCA** inside the **screening window**. It ends when an update moves the distance outside the threshold, or when **TCA** leaves the window. There is no acknowledgement and no ticket. A threshold change takes effect on the next **screening run**. Two identities are two alerts.

## Considered options

- A ticket the **operator** acknowledges and closes.
- A latched alert that stays open after the miss distance grows or the **TCA** passes.
- A new alert on every update of the same identity.

## Consequences

- The live set of alerts is a function of the latest **close approaches**. Restart and display logic have to preserve identity, or the same encounter looks newly raised.
- There is no workflow state to synchronize with another system.
