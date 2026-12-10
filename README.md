# ENG RACER

An endless-highway traffic game in the spirit of the mobile game **Traffic Racer** (Soner Kara):
weave through traffic as fast as you dare, overtake close for bonus points, drive on the wrong side in
Two-Way mode, beat the clock in Time Trial. The difference: **every vehicle you can drive is one of
the engines from `../engine_simulator`**, running its full physics (cylinder pressures, ECU, clutch,
gearbox, the vehicle's mass, drag and tyres) at 40 kHz with its own synthesised engine sound. The
speed you see on the dial comes from that simulation.

![Endless, suburb](docs/endless_suburb.png)

| | |
|---|---|
| ![Two-Way at night](docs/twoway_night.png) | ![A bike in the desert](docs/bike_desert.png) |
| ![Menu](docs/menu.png) | |

## Build and run

You need what the engine simulator needs (SFML 3, a C++20 compiler), and the simulator built once,
because the game loads its engine meshes (the firing order and cylinder geometry come from them):

```bash
make -C ../engine_simulator      # once: builds the simulator and its meshes
make                             # builds ./eng_game
./eng_game                       # menu
```

`ENGSIM=/path/to/engine_simulator make` (and `--engsim DIR` or `ENGSIM_DIR` at run time) point it
elsewhere. The font comes from the simulator's folder too.

## Controls

| Key | |
|---|---|
| W / Up | Throttle (the real engine's pedal) |
| S / Down / Space | Brake |
| A / D or Left / Right | Steer across the lanes |
| H | Horn |
| C | Camera: chase, far, bumper (on the hood, facing wherever the vehicle faces, rolling with a bike's lean), side (turns with the vehicle; shows wheelies best). Kept between runs |
| T / Z / E / Q | Gearbox: cars automatic -> DCT -> manual with clutch, bikes automatic <-> manual / sport mode (in a car's manual: DCT <-> clutch) / shift up / down |
| Left Shift | Handbrake: locks the rear wheels to slide on purpose (see Handling) |
| Alt / Option | Clutch, in manual (see below) |
| V | Bikes: wheelie control on / off (kept for later runs) |
| M | Mute |
| P / Esc | Pause / menu |
| Up / Down, Left / Right (paused) | Settings: master, engine and effects volume, and the steering (assisted or manual), saved to `settings.txt` |
| R | Restart |

Menu: Up/Down pick a row, Left/Right change it (mode, vehicle, stock/tuned version, world), T toggles
the tuned version, Enter starts.

## Modes and scoring

Modelled on Traffic Racer's rules:

- **Endless**: four lanes one way. Points accrue with speed above 50 km/h; above 100 km/h the rate is
  x1.5 (HIGH SPEED) and passing a car closely is a **near miss** (+100, or +200 for a **close call**
  under 0.6 m), chained into unlimited combos within 3 s. One crash ends the run, but a glancing
  contact from the side (changing lanes into a car, or one merging into you) is only a **scrape**: you
  bump apart (see Collisions) and lose the combo. Head-on and rear-end hits are crashes.
- **Two-Way**: two lanes each way. Driving against the traffic in your lane doubles the rate (OPPOSITE
  LANE x2): an oncoming lane going up the road, or one of your own lanes going back down it. Near
  misses with oncoming traffic are worth +100 more.
- **Time Trial**: 60 s on the clock, +30 s at every 2 km checkpoint; your score is the distance.

Speeds and distances for scoring are measured along the road: driving back down it (or across it)
scores nothing, the distance is the furthest you have got, and near misses count cars passing you
the way you are going.
- **Free Ride**: no score, no game over: a crash throws you as the impact does (see Collisions) and you drive on. The menu's TRAFFIC row (or `--no-traffic`) turns the traffic off for an empty road.

The traffic gets denser the further you go. Best scores per mode and vehicle are kept in
`highscores.txt`. The slow Yamaha MX King 150 gets traffic and thresholds scaled to 62 % so it stays
playable.

## Handling

The simulator moves the vehicle along the road; the sideways part is the game's (`handling()` in
`game/game.hpp`):

- **Two axles**: the body has a heading and a rotation rate, and its path has a direction. The angle
  between them is the body's slip. The front and rear tyres each see their own slip angle (the front's
  less the steering) and push sideways along a curve that peaks (`slipPeak`, about 7 degrees for a car)
  and falls off a little past it. Each axle grips up to mu times its own load: the static weight
  split, shifted forward under braking and back under power, less the force it already passes along
  the road (the drive on the driven wheels, braking by the brake bias). The sideways forces turn
  the path; their moment about the centre of mass turns the body. So a front that runs out first
  understeers, and a rear that runs out first lets the tail come round. That happens from lifting or
  braking mid-turn, too much power on a rear-driven car, or the handbrake. Opposite lock catches it.
  Each vehicle has its own layout (`chassisFor` in `game/models.hpp`): front-, rear- or all-wheel
  drive, weight on the front, centre-of-mass height. The rear tyres grip a quarter more than the
  front, so the cars understeer at the limit and the tail stays put unless you provoke it.
- **Wheelspin**: the simulator's wheels can't spin, so half the drive beyond the driven axle's grip is taken
  off the speed instead, and that axle has no sideways grip left. Too much power mid-corner steps the
  tail out of a rear-driven car, or pushes a front-driven one wide. The engine pushes along the nose,
  so power holds a drift and turns its path toward the nose.
- **Traction control** (pause screen, on by default): cuts the throttle as a driven axle nears its
  grip (drive and cornering together), and hard when the tail steps out under power. It also does
  stability control, braking single wheels (twice as hard as one wheel's brake alone would) for a yaw moment that keeps the body turning with its
  path, at some cost in speed. It stays out of the way while the handbrake is held, then catches the
  slide when you let go. A TC light next to the pedal bars shows when it acts ("TC OFF" when it's off).
- **Steering**: the keys are on/off, so the front wheels turn in at a finite rate and return to centre
  faster. Holding a key keeps turning the car further, and letting go leaves it pointing where it got
  to: steer back to straighten up. Full lock (about 34 degrees for a car, 26 for a bike) is there at
  parking speeds. At speed, assisted steering (the default) gives just the angle the grip left can
  hold (92% of it, as the driver last felt it, following changes over about 0.3 s), so holding a key
  turns as hard as possible without sliding. Steering against a slide gets as much lock as the slide's
  angle and a little more, to catch it. **Manual steering** (pause screen) is full lock at any speed.
  Below a walking pace the car just follows its wheels (a circle about 8 m across at full lock).
- **Bikes** turn by leaning. With assisted steering the keys ask for a lean (up to 80% of what the
  tyres can hold right now) and the bars are turned to get there, which means **countersteering**:
  to lean right the front first flicks left and the bike drifts a touch left as it falls into the
  turn, then the bars turn in just enough to hold the lean. The lean is an inverted pendulum (gravity
  pulls it over, the cornering pull stands it up), tipping in (half again quicker than its natural rate) at a rate it can still stop at the goal,
  so a full flick from one side to the other takes under a second. The path is the bars'
  own curve, up to what the tyres give with the frame balanced between them: a light front under
  power, or a light rear braking, holds less lean. Below about 20 km/h (fully by 11), and with the front wheel up,
  the bars steer directly. Braking leaned over stands the bike up (the front tyre's braking force,
  off to the side of the steering axis, turns the bars in), so it runs wide rather than falling in,
  and the brake key squeezes a bike's brakes on over 0.12 s instead of grabbing them. With traction control on, a bike also has the IMU aids that go with
  leaning: lean-aware traction control, cornering ABS (the brakes get only the grip the lean leaves)
  and engine-brake control (the throttle is cracked open when the engine would brake the rear too
  hard). Leaned past what the tyres hold, they slide rather than let go: up to 80% past their grip
  (at least half their usual grip, so power that lifts the front still leaves a moment) the bike
  holds its lean but runs wide, the rear steps out and the screen shakes; roll off (or off the
  brakes) and it gathers itself up. Keep it on until the rear is 50 degrees out, or lean 70 degrees,
  and it goes down: a **lowside**, which is a crash
  (in Free Ride it costs most of your speed and you're picked back up). **Manual steering** turns
  the bars directly instead, on the tyre model above (up to the grip's curve plus a little slip at
  speed), and the lean just follows the turn; there a rear sliding past 50 degrees off its path
  lowsides. Opposite lock and the handbrake get no extra lock on a bike.
- **Handbrake** (Left Shift): locks the rear wheels. They brake on nearly all their grip and keep
  only 30% of it sideways, so the tail swings out with the steering (assisted steering allows at least
  60% of full lock while it's held). Let go and the rear grips again: hold the slide with opposite
  lock and power, or let it straighten.
- **The road**: the car can turn all the way round and drive back down the road. The guard rails are
  walls: hitting one at an angle costs the speed going into it (at most 15% of it) and lines the car
  up along it, facing up or down the road, whichever is nearer, glancing off a little, with a bang and
  a burst of sparks. Pressing on along it grinds (a scraping sound, a stream of sparks, about 0.15 g
  of drag). The traffic around you follows
  the way you are going: going back down the road, it is kept and spawned ahead of you there.
- **Collisions** (`game/rigid.hpp`): vehicles are rigid boxes on the road, each with its mass (the
  simulator's for yours, rider included; about 1.2 t for a hatchback up to 18 t for a semi, in
  `trafficMass` in `game/world.hpp`) and its turning inertia. A contact is one impulse at the point
  where they touch: restitution 0.15 (crumpling bodywork gives back little of the bounce), and the
  panels' friction (0.5) against their sliding past each other. So a rear-end costs you the closing
  speed in proportion to the other's mass (a truck barely moves and you bounce off it, a car is
  shoved ahead), and an off-centre hit turns both: a hit car spins away, and your car's turn goes into
  its yaw rate, so the tyres then fight the slide (or don't, past their grip, and you spin out). The rules
  stay as they were: what counts as a scrape or a crash is decided on the contact as it comes, and
  a shallow one closing slower than 1.5 m/s is just a nudge. A car you crash into is **wrecked**: it
  slides to a stop as a free body, its wheels rolling along its nose with the brakes on (0.6 g), its
  sideways slide scrubbed off at 0.8 g, spinning down, kept in by the rails. Wrecks are solid: you
  bump into them without it counting as another crash, and a wreck that hits a car harder than 4 m/s
  wrecks that one too (a pile-up). After a run ends, your sliding car does the same. A car you
  only scrape is driven on: its driver keeps it straight, so it only takes the push and catches it.
- **Grip**: mu comes from the vehicle (`tyreGrip` in `game/models.hpp`: 1.0 for the cruiser and
  underbone up to 2.6 for the F1 car's downforce), made 25% more, times the world's grip, of which a
  slippery road only takes half (Suburb 1.0, Night 0.96, Desert 0.93, Snow 0.75). The world's grip also caps the brakes (which are 30% stronger than the simulator's), though never
  below what a grip of 0.8 would give, so the car still stops on snow and sand.
- **Turning costs speed**: the tyres' forces along the path (scrub, much more in a slide) go into the
  simulation as an equivalent uphill grade, so the engine and gearbox feel it.
- **Body motion**: a bike leans as its roll (above); a car rolls out of the turn.
- **Grip meter** (bikes, lean steering): the GRIP bar over the pedal bars is the lean against what the
  tyres hold right now (power and brakes take some): green, amber from 80%, red and SLIDING past it,
  with the lean in degrees beside it. The BRAKE bar shows a bike's brakes squeezing on. The nose dives under braking and squats under power (gear changes show).

- **Wheelies** (bikes): the bike and rider pivot about the rear tyre. Drive force lifts the front
  through the centre of mass's height and gravity holds it down, balanced so the front lifts at the
  acceleration the simulator's wheelie control holds a bike to (about 1.05 g). With the control on
  (the default) the front stays down. Switch it off with V and the strong bikes (S 1000 RR, H2,
  Panigale V4, F4 RR) lift in 1st and 2nd at full throttle. Manual mode (T) and a downshift (Q), or
  a slow corner, get you there. Tap the throttle to hold it and ease off or brake to bring it down.
  It balances at about 46 degrees; beyond that gravity pulls it further up, and you can stand it vertical, but only the brake brings it back from there. Past 95 degrees it loops over, which is a crash (in Free Ride it only costs speed). Steering
  is weak with the front up. A wheelie of a second or more scores 100 points a second, or 150 past
  30 degrees. The RSV4, ZX-10R, MX King and Road Glide don't make enough drive force to lift it.

**Manual and the clutch.** T switches to manual in the gear that suits the road speed. A car goes
first to DCT (dual-clutch style, no pedal needed, the default manual) and with another T to the
real manual, where Alt (Option on a Mac) is the clutch for changing gear and pulling away (and stopping in gear
without it stalls the engine); a third T is automatic again. The gauge says AUTO, DCT or MANUAL. Bikes shift with their quickshifter (the Road Glide and MX King
clutchlessly), and the game works their clutch lever at low speed: in when stopped or rolling off,
out once the revs are up, and down to 1st at a standstill. Hold Alt to work it yourself:
rev it and let go for a launch (a wheelie, with the control off), or stall it. A stalled engine
restarts as soon as the clutch is in or the box is in neutral. The GAS, BRAKE and CLUTCH bars at the lower
left show the controls as the simulation has them (the clutch as pedal or lever travel), so you
can watch the automatic, the DCT or the bikes' auto clutch work it too. The gearbox's refusals (a downshift
that would over-rev, a gear that needs the clutch) pop up on screen. Wheelie control also watches
the bike's pitch and rolls the throttle off as the front comes up, so a launch in 1st only pops it.

`--test` prints the grip, the peak lateral acceleration, the time spent sliding and, for bikes, the
wheelies. `--no-wheelie-control` starts with the control off, `--camera side` (or chase, far, bumper) picks the view, and `--floor-it` with it loops one over.

## Vehicles and models

All engines of the simulator (`./eng_game --list`), each with its tuned version where it has one:

| Engine | Model |
|---|---|
| `inline4` (Honda Fit gearing) | hatchback |
| `rs3` | sport hatch with wing |
| `agera-r` | hypercar |
| `laferrari` | hypercar, long and low, in red |
| `lfa` | supercar |
| `rb26` | coupe with wing |
| `mustang-v6` | muscle car |
| `ca2006` (F1 V8) | open-wheel single-seater |
| `v4`, `rsv4`, `s1000rr`, `h2`, `zx10r`, `f4rr` | sport bike with rider (each its own colours) |
| `mxking` | underbone |
| `road-glide` | cruiser with batwing fairing and saddlebags |

Traffic: hatchbacks, sedans, taxis, SUVs, pickups, vans, buses, box trucks, semis and motorbikes, in
several colours. Traffic keeps its lane, follows (and brakes for) whatever is ahead, including you, and
changes lanes with its indicators on first, only into a gap big enough for the closing speed (the
car behind it follows it from the moment it commits). All models are simple low-poly meshes built in code
(`game/models.hpp`): boxes, slanted boxes, cylinders and blobs, no files.

Worlds: Suburb, Desert, Snow and City Night (lit windows, street lamps, headlight pools on the road).

## Testing

```bash
make -f eng_game.mk test                         # collision unit tests, then 7 headless runs (cars and bikes, every mode)
make -f eng_game.mk test-rigid                   # only the collision unit tests (no simulator needed)
./eng_game --vehicle h2 --tuned --mode twoway --test 60     # one headless run, printed
./eng_game --vehicle lfa --screenshot out.png --at 10       # play 10 s on the autopilot, save a frame
```

`--test` drives a run with the built-in autopilot and checks that traffic never overlaps, wrecks stay
out of other vehicles (under 0.5 m deep; it prints the deepest and the pile-ups), the run moves, the
engine makes sound and every frame's simulation fits in 1/60 s. The crash line gives the closing speed and both
vehicles' speeds before and after. `tests/rigid_test.cpp` checks the collision physics on its own:
contact normals and points, momentum and angular momentum kept, energy never gained, the spin's direction. `--autopilot` lets it
drive in the window too; `--floor-it` drives flat out in a straight line (to see a crash).

The autopilot judges each lane by how long it could keep its speed there, looking at every vehicle
ahead (a car closing on a slower one counts at that one's speed), and cuts across several lanes at
once when every lane crossed stays clear for as long as the move takes. It brakes with the
vehicle's own brakes for whatever is in its path, counts cars that are indicating or sliding into a
lane, and gets out of the way of oncoming traffic rather than braking for it. It drives for
average speed, not points: `--test` prints the run's average (distance over the whole run after the
countdown, so a crash counts as standing still for the rest of it). Its tunables (`apConfig` in
`game/game.hpp`) can be set per run, e.g. `--ap gasK=1.3,hugRange=30` (`hugRange` > 0 makes it hug
slower cars for near misses); the defaults were picked from headless sweeps of the `make test` runs
over 16 seeds, 90 s each, and checked on 24 others.

Checked on Linux (Ubuntu 24.04, SFML 3.0.2, Mesa under Xvfb): all 15 engines in stock and tuned
form pass a headless run, and a full session was driven with simulated key presses (menu, start,
throttle, steering, crash, pause). The game runs its simulation 10-30x faster than real time.
Sound could not be listened to there (no audio device); the samples were measured instead.

## Layout

```
eng_game.cpp      entry point: options, menu, the run loop, HUD, --test and --screenshot
game/gfx.hpp      low-poly mesh building and fixed-function OpenGL drawing
game/models.hpp   the 3D models: cars, trucks, bus, bikes and riders; which model each engine gets
game/world.hpp    environments, scenery, road geometry, traffic and its driving, wrecks and pile-ups
game/rigid.hpp    2D rigid-body collisions: box contacts and the impulse between two vehicles
game/player.hpp   the player's vehicle: the simulator's engineSim + engineSound + audio stream
game/game.hpp     the rules: steering, scoring, near misses, collisions, modes, high scores
game/draw.hpp     drawing the world, the vehicles and the chase camera
game/sfx.hpp      synthesised crash, whoosh, horn and beeps
tests/            unit tests (rigid_test.cpp: the collision physics)
```

Like `engine_sim.cpp`, the game is one translation unit that includes the simulator's `src/` and
`engines/all.hpp` (generated by the simulator's Makefile), so a new engine added to the simulator
shows up in the game's menu after a rebuild (it gets a generic sedan or sport bike model until it has
its own line in `playerModelFor`).
