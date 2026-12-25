# A departed primary or secondary is removed from the store

On a live **screening run**, only **primaries** in the **operator configuration** are screened, and only against the catalog then in the **assessment store**. A stored **close approach** whose **primary** is no longer configured is removed, and its **alert** ends. A stored **close approach** whose **secondary** is absent from a successfully refreshed catalog is removed, and its **alert** ends. A catalog fetch that fails leaves the **element sets** and those **close approaches** unchanged. The end names the cause: **primary** removed, or **secondary** absent.

## Considered options

- Keep alerting for a **primary** after it leaves the configuration, until the **operator** deletes the store.
- Treat a missing **secondary** in a good catalog the same as a failed download, and freeze the **close approach** forever.
- Delete every stored **close approach** whose object is missing even when the download failed. A partial file would clear the **alert list**.

## Consequences

- Decay, an unmatched root, the threshold, and the **screening window** remain separate end causes.
- A failed catalog fetch cannot by itself end an **alert**.
- A catalog refresh is successful only when every group fetch succeeds and the merged **catalog** stays at least 90% of the previous count. Anything short of that keeps the previous **element sets** and removes nothing for absence.
