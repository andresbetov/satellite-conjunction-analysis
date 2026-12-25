# Conjunction assessment

This context predicts **close approaches** for each **primary** an **operator** is watching. It exists so screening, alerts, and validation use one language for an encounter.

## Language

### People and objects

**Operator**:
The person who sets the **operator configuration** and who reads the **alert list**. This context has one operator.
_Avoid_: user, account, analyst

**Operator configuration**:
The **primaries**, the miss-distance threshold, and any **hard-body radius** overrides. It is separate from the **assessment store**.
_Avoid_: assessment store, account settings

**Catalog**:
The public set of Earth-orbiting objects, including debris, analyst, deep-space, and decaying objects. Each object has one **catalog number** and one **element set**.
_Avoid_: SATCAT, constellation, group

**Catalog number**:
The NORAD catalog number that identifies one object in the **catalog**. It is not reused, and it includes numbers above 99999.
_Avoid_: COSPAR designation, satellite number, NORAD ID

**Primary**:
A **catalog** object the **operator** watches, named by **catalog number**. A **close approach** is assessed for its primary.
_Avoid_: protected object, asset, satellite of interest, chief, target

**Secondary**:
A **catalog** object other than the **primary**, screened against that primary. It may itself be a **primary** of another **close approach**.
_Avoid_: debris, conjuncting object, chaser

**Element set**:
The public general-perturbations elements for one **catalog** object at one epoch. A supplemental publication is the **element set** when it exists; otherwise the standard publication is. The class is part of the element set.
_Avoid_: TLE, ephemeris

**Element-set age**:
The UTC duration from an **element set**'s epoch to the **TCA** of a **close approach**. Each object on the close approach has its own age.
_Avoid_: TLE age, days since epoch

**Reference ephemeris**:
A sampled history of geocentric position and velocity for a **primary**, in the **encounter frame**. It covers a **TCA** that lies on the closed span from its first sample through its last, and a **secondary** has none.
_Avoid_: Horizons, OEM, force-model ephemeris, state vector

**Hard-body radius**:
The radius of the sphere that stands for one **catalog** object when a collision probability is computed. The **operator** may set one for a **catalog number**.
_Avoid_: RCS, radar cross section, dimensions

### The encounter

**Close approach**:
One local range minimum directed from a **primary** to a **secondary**, inside the **screening window**, under one **close approach identity**. It has a **catalog miss distance**, an **authoritative miss distance**, a **relative state**, a **combined covariance**, and both **element-set ages**.
_Avoid_: conjunction, DCA, event, magnetic conjunction, pair

**Close approach identity**:
The sameness of one local range minimum of a **primary** and a **secondary** across updates. Roots in one **screening run** are different identities, and a later root is an existing identity only when it is that identity's nearest **TCA** inside the allowance: one-quarter of the primary's orbital period, at least 20 minutes and at most 6 hours.
_Avoid_: conjunction event, track, CDM

**TCA**:
The time of closest approach, in UTC: the instant when the range between the two objects of a **close approach** is smallest.
_Avoid_: closest-approach time, epoch, TDB

**Screening window**:
The interval from the UTC instant a **screening run** starts until seven days ahead. Every **primary** and every regime uses this same interval.
_Avoid_: lookback, historical window

**Encounter frame**:
GCRF, the frame in which a **close approach**'s **relative state** and both miss distances are computed.
_Avoid_: TEME, ECI, ECEF, ITRF

**Miss distance**:
The range, in kilometers, between the two objects of a **close approach** at **TCA**.
_Avoid_: DCA, distance of closest approach, minimum range

**Catalog miss distance**:
The **miss distance** from both objects on their **element sets**. **Screening** and comparisons with public reports use it.
_Avoid_: SGP4 range, minimum range

**Reference miss distance**:
The **miss distance** from the **primary**'s **reference ephemeris** and the **secondary**'s **element set**, present only when that ephemeris covers **TCA**.
_Avoid_: Horizons range

**Authoritative miss distance**:
The **reference miss distance** when it exists, and the **catalog miss distance** otherwise. The **operator**'s threshold applies to it.
_Avoid_: true range, best distance

**Relative state**:
The position and velocity of the **secondary** minus the **primary**, in the **encounter frame**, at **TCA**. The primary is at the origin, and **miss distance** is the length of the position.
_Avoid_: relative navigation, nav solution, state vector, primary minus secondary

**Assumed covariance**:
The diagonal radial, in-track, and cross-track position uncertainty of one object at **TCA**. An **element set** grows the in-track term with **element-set age**. A **reference ephemeris** uses a smaller fixed uncertainty.
_Avoid_: estimated covariance, orbit-determination covariance, 6×6

**Combined covariance**:
The independent sum of the two **assumed covariances** on a **close approach**, expressed in the **encounter frame**.
_Avoid_: joint covariance, correlation

**Combined hard-body radius**:
The sum of the two **hard-body radii** on a **close approach**.
_Avoid_: miss distance, screening gate

**Encounter plane**:
The plane through the relative position at **TCA**, perpendicular to the relative velocity. The **assumed collision probability** is computed in this plane.
_Avoid_: RIC plane, orbital plane

**Dwell time**:
The **combined covariance**'s 1-σ along the relative velocity, divided by the relative speed of the **close approach**.
_Avoid_: encounter duration, time in gate

**Short-term encounter**:
A **close approach** whose **dwell time** is at most 60 seconds. Zero relative speed is not a short-term encounter.
_Avoid_: fast encounter, linear encounter

**Assumed collision probability**:
Chan's two-dimensional collision probability in the **encounter plane** for a **short-term encounter**, from the **combined covariance** and the **combined hard-body radius**. It is absent on any other **close approach**, and it does not open or close an **alert**.
_Avoid_: true probability, operational Pc, maximum probability

**Maximum collision probability**:
Alfano's maximum collision probability for a **short-term encounter**, at a radial : in-track : cross-track shape of 1 : 3 : 1, using the **combined hard-body radius**. It is a comparison field, absent on any other **close approach**, and it does not open or close an **alert**.
_Avoid_: SOCRATES probability, max prob

**Alert**:
The condition of a **close approach identity** whose **authoritative miss distance** is within the **operator**'s threshold and whose **TCA** is inside the **screening window**.
_Avoid_: CDM, warning, notification, conjunction report, acknowledgement, ticket

**Alert priority**:
The rank of an **alert**: **critical** or **watch**. Critical means the **authoritative miss distance** is at most 1 km, or the **assumed collision probability** is at least 10⁻⁴. Critical ranks before watch, then smaller authoritative miss distance, then higher assumed collision probability.
_Avoid_: severity, maximum probability rank

**Alert list**:
The **alerts** published after a live **screening run**, in **alert priority** order. A **close approach** inside the **screening gate** but outside the threshold is not on it.
_Avoid_: dashboard, gate list

**Alert transition**:
A record that an **alert** began, ended, or changed **alert priority**. An end names the cause: the threshold, the **screening window**, no matching root, the **primary** leaving the **operator configuration**, the **secondary** leaving the **catalog**, or decay.
_Avoid_: ticket, acknowledgement

**Run summary**:
The figures published with an **alert list** about that **screening run**: admissions, propagation omissions, **alerts** by **alert priority**, catalog refresh, and **reference ephemeris** coverage.
_Avoid_: dashboard, telemetry

### The work

**Conjunction assessment**:
Predicting **close approaches** and raising an **alert** for the **operator**.
_Avoid_: relative navigation, space situational awareness

**Screening gate**:
The greatest of 50 km and the **operator**'s miss-distance threshold, applied to the **catalog miss distance**.
_Avoid_: screening volume, keep-out sphere

**Screening**:
Admission of a **primary**–**secondary** pair as a **close approach** when its **TCA** is inside the **screening window**, its **catalog miss distance** is within the **screening gate**, and neither **element set** reports decay at or before **TCA**. A catalog minimum inside the gate is admitted.
_Avoid_: sieve, all-on-all

**Assessment store**:
The durable record of the latest **element sets**, **reference ephemerides**, and live **close approaches**. A restart reloads it and keeps each **close approach identity** already recorded.
_Avoid_: database, cache, snapshot

**Screening run**:
One execution of **screening** on a frozen copy of **element sets** and **reference ephemerides**. Runs do not overlap.
_Avoid_: pass, scan, tick

**Validation run**:
A **screening run** at a supplied clock on supplied inputs. It raises no **alert** and does not use the **assessment store**. It compares a public minimum range with the **catalog miss distance** and records the **position residual**.
_Avoid_: backtest, live run

**Position residual**:
The position difference, in the **encounter frame** and over the **screening window**, between a **primary** on its **element set** and that primary's **reference ephemeris**. It leaves the **authoritative miss distance** unchanged.
_Avoid_: reference miss distance, accuracy
