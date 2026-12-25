# The catalog is a merged set of every GP group

CelesTrak publishes general perturbations by group, and a **catalog number** can appear in more than one. A refresh every two hours fetches every published GP group in OMM, one request at a time, and merges by **catalog number**, keeping the latest epoch. It then fetches the supplemental sources the same way. Where a supplemental **element set** exists, it replaces the standard one even when its epoch is older. The **operator** does not choose a subset of groups.

The refresh is successful only when every GP and supplemental fetch succeeds and the merged count of **catalog numbers** is at least 90% of the previous successful merge. Otherwise the previous **element sets** stay, and no **close approach** is removed because an object is absent. The first merge has no previous count and is accepted as it is. The **run summary** records a rejected refresh. The set of groups is whatever CelesTrak publishes as current groups at that refresh, not a list frozen in the source tree.

## Considered options

- One GP group, such as active payloads. Debris and analyst objects would never be **secondaries**.
- A single all-objects file. CelesTrak does not publish one.
- Accept any parsed download, including a truncated one. The removal rule would then end **alerts** for every missing **secondary**.
- Let a failed supplemental fetch succeed with standard elements only. Miss distances would change because the supplemental set silently disappeared.

## Consequences

- The two-hour catalog cadence is one pass through the groups, not a per-group timer.
- A shrink of more than 10% keeps the previous **catalog** and therefore keeps stored **close approaches**.
- Decay still removes an object that is present and marked decayed. Absence removes an object only after a successful refresh.
