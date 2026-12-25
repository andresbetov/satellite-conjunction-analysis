# Validation compares the catalog miss distance and does not alert

A **validation run** is a **screening run** at a frozen clock on **element sets**, an optional **reference ephemeris**, a public report, and a clock supplied for that run. It does not read or write the **assessment store**, and it raises no **alert**. A public SOCRATES row matches a **close approach** when the unordered **catalog number** pair is the same and the published **TCA** lies inside the **close approach identity** allowance. The quantity compared is that row's minimum range against the **catalog miss distance**. The **reference miss distance** is not required to match. The run also records the **position residual** of the **primary**'s **element set** against its **reference ephemeris** in GCRF over the **screening window**. That residual does not change the **authoritative miss distance**. Element-set class and **element-set age** are reported beside the public days-since-epoch.

## Considered options

- Compare the **authoritative miss distance**, or the **reference miss distance**, to SOCRATES. Those figures are not what SOCRATES computed.
- Let a validation run raise **alerts** into the live set.
- Validate only by watching the live process, with no frozen clock.

## Consequences

- The number the **operator** acts on and the number checked against SOCRATES are different on purpose.
- A past public file can be reproduced without backfilling the live **screening window**.
- An epoch or class mismatch stays visible when the ranges disagree.
