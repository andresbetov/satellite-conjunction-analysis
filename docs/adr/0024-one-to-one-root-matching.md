# Roots in one run stay distinct, and matching across runs is one-to-one

Inside one **screening run**, each accepted root is its own **close approach**, however close the **TCAs** are. Across runs, a new root matches a stored **close approach identity** of the same **primary**, **secondary**, and direction only when the **TCA** difference is inside the allowance. Each new root matches at most one stored identity, the nearest **TCA**, and each stored identity matches at most one new root. Two new roots inside one identity's allowance leave the nearer with that identity and start a new identity for the other. An equal distance prefers the earlier **TCA**. After a successful screen of that pair, a stored identity that matched nothing is removed and its **alert** ends. Propagation failure still freezes that pair. Decay still removes it.

## Considered options

- Let the allowance merge two roots found in the same run when their **TCAs** differ by less than 20 minutes. A double minimum would collapse into one **alert**.
- Let several new roots update one stored identity. The **alert list** would keep a stale twin.
- Leave an unmatched stored identity in place after a successful screen. The **operator** would keep an **alert** for a pass that is no longer inside the **screening gate**.

## Consequences

- A public-report match uses the same one-to-one rule: one published **TCA** binds to the nearest **close approach** inside the allowance.
- Removing an unmatched identity ends the **alert** through an **alert transition**.
- The allowance from the primary period still decides whether a moved **TCA** is the same pass.
