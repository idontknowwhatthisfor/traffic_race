# Autopilot rework: driving the new steering

The player's steering is now a real-turning bicycle model (`handling()`, `game/game.hpp:416`). The
autopilot (`game::autopilot()`) was written for the old model. It needs the changes below before it
drives safely again. The lane-choice logic (lane values, `reachable`, the danger escape, speed
control) is not the problem and should mostly stay as it is.

## Update: two-axle handling

Since this doc was first written, `handling()` has become a two-axle model: front and rear slip angles
(`slipF`, `slipR`), per-axle loads and grip, wheelspin, and traction and stability control. The body's
heading `yaw` is now separate from the path `psi`: the car can slide (`bodySlip()`). What it means for
the work below:
- In step 1.3, aim the **path** `psi` with the steering. In step 1, the body can point elsewhere
  while sliding. Keep `|bodySlip()|` small (under ~3°) and don't ask for more than ~0.8 of `availGrip()`.
- The step from the wheels' angle to the path's curve is no longer instant: the body has to rotate
  first (about 0.2–0.4 s). Lead the steering accordingly.
- `controls::handbrake` stays off. Traction control (`tractionControl`) is the player's setting; the
  autopilot doesn't need it, but it helps if it's on.
- Bikes now **lowside** (a crash) when their slip passes 30° (`BIKE_FALL_SLIP`), and their steering is
  capped at speed. With the current autopilot, a bad lane cut lowsides the MX King at 78 km/h
  (`make test`, mxking timetrial, seed 7).

## What changed in the steering

| | Old | New |
|---|---|---|
| What `controls::steer` (-1..1) sets | a target **sideways speed**, `steer x latCap(v)`, at most 4.6 m/s (car) or 5.5 m/s (bike) | the **front wheels' angle**, `steer x steerLock(v)` |
| Sideways speed | approached directly, capped by `latCap` | `v sin(psi)`, where the heading `psi` turns at `aLat / v` and **stays** when the wheel is straight again |
| How hard it can turn | `latCap` | grip only: `aLat` is clamped to the friction circle; full keys ask for 95% of the grip left (`availGrip()`, followed over ~0.3 s), so they don't slide by themselves |
| Road edges | soft clamp on `px` | walls: hitting one costs `v (1 - cos psi)` of speed (`pv->knock`) and sets `psi = 0` |
| Forward progress | `v dt` | `v cos(psi) dt` |

The new state and helpers, all members of `game`:

- `psi`: the path's heading relative to the road, in rad (+ points toward +x, ±PI is back down the road), wrapped to -PI..PI. The car can turn all the way round.
- `steerAng`: the front wheels' angle, in rad, after the ramp (steering rate 4/s in, 8/s back to centre).
- `wheelbase()`: taken from `pmodel.wheels`, or 0.6 x L if those are missing.
- `steerLock(v)`: the wheel angle that full input gives at speed v: `min(lock, atan(wb x 0.95 keyGrip / v^2))` (0.8 while sliding), where `keyGrip` follows `availGrip()` with a 0.3 s lag. `availGrip()` is the friction-circle grip left after braking or accelerating; use it for the controller's limit in 1.3 too (it's already factored out).
- `manualSteer`: the player's pause-screen setting. When it's on, `steerLock(v)` returns full lock at any
  speed. The controller's step 4 divides by `steerLock(v)`, so it still works, but use the
  assisted formula for its own limits. `controls::handbrake` (drifting) should stay off for the autopilot.
- `setLatV(lv, v)`: sets `psi` from a wanted sideways speed. Free Ride's crash knock-back uses it.

So steering is now a **double integrator**: wheel angle → heading rate → sideways speed → `px`. A
position-only controller on it oscillates.

## Why the current autopilot fails

`c.steer = clamp(steerK * (aim - px) / latCap(v), -1, 1)` (`game.hpp:369`) gives full lock from
about 2.3 m off the line. The heading keeps building until the car crosses `aim`, then the same rule
counter-steers equally hard: overshoot, a slide, and often a crash. Sideways speeds reached 14.8 m/s
(old cap: about 4.6).

`make test` (60 s, seed 7), before and after the steering change, with the autopilot untouched:

| Run | Before: average km/h, crashes | After | Crash (after) |
|---|---|---|---|
| lfa endless | 103.4, 0 | 82.2, 1 at 46.9 s (survives since the collision fix, which moved the run) | taxi, latV 1.5, sliding 6.9 s in total |
| inline4 twoway | 105.3, 0 | 60.0, 1 at 29.7 s | oncoming box truck, latV -3.7 |
| s1000rr endless | 114.2, 0 | 76.8, 1 at 43.3 s | |
| mxking timetrial | 61.0, 0 | 27.4, 1 at 18.2 s | hatchback, latV -6.0 |
| road-glide free | 103.2, 0 | 97.1, 0 | |
| ca2006 twoway | 104.2, 0 | 35.4, 1 at 12.5 s | van, **latV 14.8** |
| agera-r endless | 111.0, 0 | 43.9, 1 at 19.5 s | SUV, latV 5.2 |

Every run still prints **PASS**, because the pass check (`eng_game.cpp:212`) ignores crashes (see 5).

## Changes needed

### 1. Steering controller: a cascade instead of a P on position (`game.hpp:369`)

Control each integrator in turn, from the outside in:

1. **Position → sideways speed**: `latVWant = clamp(steerK * (aim - px), -latVMax, latVMax)`.
   Keep `latVMax` near today's `latCap(v)` (rename it), so the lane-change timing in 2 still holds.
2. **Sideways speed → heading**: `psiWant = asin(clamp(latVWant / max(v, 1), -0.9, 0.9))`. Also cap it well below that, e.g. 0.5 rad,
   because nothing stops the car turning past 90° now. If `cos(psi) < 0` (facing back down the road, e.g. after a
   Free Ride knock), first steer toward `psi = 0`, taking the shorter way round, before any lane logic.
3. **Heading → lateral acceleration**: `aWant = headingK * (psiWant - psi) * v`, clamped to a share of
   the grip, e.g. `gripFrac * avail` with `gripFrac` about 0.8. The autopilot must **never** ask for
   more than the tyres give: past 1.0 it slides (`sliding` has hysteresis and costs 15% of the grip).
   `availGrip()` (in `game.hpp`) gives `avail`; `handling()` uses it too.
4. **Lateral acceleration → wheel angle → steer input**: `delta = atan(aWant * wheelbase() / max(v^2, 1))`,
   then `c.steer = clamp(delta / steerLock(v), -1, 1)`.

Then account for the **lag**: the ramp takes 0.25 s to full lock and the body yaw is on a spring.
`headingK` that is too high will ring. Either lead the error (`psi + psiRate * tLag`, where `psiRate = aLat / v`)
or tune `headingK` down until it doesn't overshoot. Start from `headingK` about 3/s and `steerK` about 1.5/s,
and sweep both.

Low speed (v < ~3 m/s, launches, after a knock): steer → heading is no longer grip-limited and
`steerLock` gives full lock. Clamp `aWant` there too, or the car swings around at walking pace.

### 2. Lane-change timing: `latCap`, `moveTime`, `tReach` (`game.hpp:203-206, 273`)

`moveTime(dx) = |dx| / latCap + 0.4` assumed the car reaches full sideways speed at once. Now the
heading has to build up and then unwind, so a move takes longer, most of all for short moves and at high speed:

- Ramp-up and ramp-down of `latV`, each about `latVMax / (gripFrac * avail)`, plus the steering ramp (about 0.25 s each way).
- A cleaner estimate: `t ≈ |dx| / latVMax + latVMax / (gripFrac * avail) + 0.5`.
  If `|dx|` is too short to reach `latVMax`, use `2 sqrt(|dx| / (gripFrac * avail))` + 0.5.
- Better still, measure it: log the time from a new `apTarget` to `|aim - px| < 0.3` in headless
  runs and fit the formula to the data.

`needFor()` (oncoming room) and `reachable()` / `crossOk()` all use `tReach`, so getting this right
matters more than the controller gains.

### 3. Commitment: a move can't be stopped instantly anymore

When a move is given up (`apAborts`) or the target changes mid-move, the car still has heading and
sideways speed. It drifts on for about `latV^2 / (2 * gripFrac * avail)` metres before it can come back.
`reachable(to, underWay=true)` and the danger escape should check the room in the lane **where
the car will actually stop drifting**, not just in `cur`. Use `px + latV * |latV| / (2 * a)` as the
predicted stop position and find its lane with `laneOf()`.

### 4. Walls

The guard rails (at `RAIL_X`, the rails' inner face, 0.83 m out past the road's edge line) are now walls.
Hitting one costs speed (`pv->knock(|cos psi|)`), and staying pressed on it drags about 0.5 g. Keep `aim`
at least `extentX() + 0.3 m` inside the edge line, and include the rail in the stop-drift check in 3
for the outer lanes.

### 5. Testing (`eng_game.cpp` headless test, `eng_game.mk` `test`)

- Fail the test on a crash (`g.st.crashes > 0` outside Free Ride), or at least print a
  `crashes` line that the `make test` grep shows. The pass check doesn't look at crashes today.
- Print the new handling numbers too: the largest `|latV|`, the largest `|psi|`, wall hits (add a
  counter in `handling()` where `knock` is called), and the overshoot past `aim` per lane change.
- Acceptance: 0 crashes and averages at or above the "before" column above on seed 7, then the
  README's sweep (16 seeds x 90 s, checked on 24 others) so the `apConfig` defaults are re-picked
  for the new model.

### 6. `apConfig` (`game.hpp:19-49`)

- `steerK` changes meaning, from (sideways speed / metre) / latCap to sideways speed / metre. Re-sweep it.
- New parameters: `headingK`, `gripFrac`, and `latVMax` as a multiplier on the old `latCap` curve.
  Add them to `set()` so `--ap` reaches them.
- `hugRange` near-miss hugging aims within 1.3 m of the lane centre. With overshoot it may need a
  bigger `hugGap`. Retest it once the controller is stable.

## Related gaps (not the autopilot, but found doing this)

- **Collisions now use the turned footprint** (fixed). Crashes test the player's box at `heading()`
  (`yaw + spin`) against each car's box with separating axes (`game::overlap`). Near-miss clearance,
  the wall and the obstacle traffic sees use the turned half extents `extentX()` / `extentZ()`. The
  autopilot's own room checks (`roomAt`, `occLo/occHi`, the hug's `want`) still use the straight
  `halfW()` / `halfL()`. Switch them to `extentX()` / `extentZ()` as part of this rework.
- Traffic gets the player's forward speed `v cos psi` (`obstacle.v`), so it brakes correctly for a
  car that is turned across the road. Nothing to do, but don't undo it.
