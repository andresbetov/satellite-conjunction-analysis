# Watch-list primaries, directed close approaches

Assessment runs from each **primary** on the **operator**'s watch list against every other Earth-orbit object in the **catalog**. A **close approach** is directed, primary toward **secondary**. When two watched objects pass each other, that geometry is two close approaches, because each primary has its own **alert**. Pairs in which neither object is a primary are not assessed. Interplanetary bodies are not in the catalog.

## Considered options

- All-on-all screening, every active payload against the whole catalog, as SOCRATES does.
- One undirected close approach per unordered pair, shared by both objects.
- Analyst objects that have no **catalog number**.

## Consequences

- The same geometry can produce two **alerts**. Their **authoritative miss distances** can differ when only one **primary** has a **reference ephemeris**.
- A public SOCRATES row is not primary-then-secondary. Its two catalog numbers are an unordered pair, so a comparison has to match the pair rather than the column order.
- Validation against those reports covers our primaries only. It does not reproduce the global report.
