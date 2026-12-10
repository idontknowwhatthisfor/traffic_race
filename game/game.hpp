// the game itself: state of a run (player, traffic, score, timers) and its rules, kept apart from
// the drawing so it can run headless (--test) for checks
#pragma once
#include "world.hpp"
#include "player.hpp"
#include "sfx.hpp"
#include "rigid.hpp"
#include <array>
#include <map>

namespace tr {

struct controls {
    bool gas = false, brake = false;
    float steer = 0.f;  // -1 left .. +1 right
    bool clutch = false;  // the clutch held in (Alt / Option): manual mode only
    bool handbrake = false;  // the handbrake (Left Shift): locks the rear wheels, to slide on purpose
};

// the autopilot's tunables (--ap name=value,... sets them; see game::autopilot)
struct apConfig {
    float brakeFrac = 0.55f;    // share of the vehicle's brakes it plans with
    float oncomingK = 1.2f;     // oncoming: room kept = closing speed x time to get out x this + 20 m
    float horizon = 8.f;        // s: a lane clear for this long is as good as any
    float switchGain = 0.6f;    // s more of clear road a lane must offer to move over
    float laneCost = 0.25f;     // s per extra lane crossed
    float oncomingCost = 1.f;   // s: two-way, the price of an oncoming lane
    float deepCost = 0.f;       // s more per oncoming lane between it and our side of the road (off: made two-way worse in sweeps)
    float behindMargin = 8.f;   // m kept to a faster car coming up behind, on top of its closing
    float steerK = 2.f;         // 1/s: sideways speed asked for per metre off the line
    float bikeLatK = 1.2f;      // 1/s: a bike's sideways acceleration asked for per m/s short of that speed (more
                                // weaves: the lean answers quickly, see ROLL_QUICK)
    float gasK = 1.3f;          // throttle only with this many times the room needed (+10 m)
    float hugRange = 0.f;       // m: how far ahead a slower car beside us starts the hug toward the line (0: no hugging, for near misses only)
    float hugGap = 0.7f;        // m of side clearance aimed for when passing it (a near miss is under 1.4 m)
    float oncomingMinKmh = 150.f; // two-way: no move into an oncoming lane below this (x the vehicle's speed scale; slow = dense traffic, no way back)
    float maxClosing = 30.f;    // m/s: no throttle while closing faster than this on a car ahead (same way) in our lane or one beside
                                // it (traffic changes lanes in front of us whatever our speed)
    float nearBonus = 1.f;      // s per slower car we will pass alongside soon, up to 2: lanes where we are overtaking (in two-way it
                                // also keeps us off the far oncoming lane, where we can get boxed in)
    float speedK = 0.f;         // s of lane value per m/s a lane's slowest car ahead (reached within the horizon) would hold us under
                                // our speed (off: faster one-way, but it ignores oncoming lanes and pushes two-way into them)
    float liftKmh = 260.f;      // above this, no throttle with anything closer than liftDist ahead
    float liftDist = 200.f;
    bool set(const std::string &name, float v) {
        struct { const char *n; float *p; } f[] = {{"brakeFrac", &brakeFrac}, {"oncomingK", &oncomingK}, {"horizon", &horizon},
            {"switchGain", &switchGain}, {"laneCost", &laneCost}, {"oncomingCost", &oncomingCost}, {"behindMargin", &behindMargin},
            {"steerK", &steerK}, {"bikeLatK", &bikeLatK}, {"gasK", &gasK}, {"nearBonus", &nearBonus}, {"hugRange", &hugRange}, {"hugGap", &hugGap}, {"oncomingMinKmh", &oncomingMinKmh}, {"maxClosing", &maxClosing},
            {"speedK", &speedK}, {"deepCost", &deepCost}, {"liftKmh", &liftKmh}, {"liftDist", &liftDist}};
        for (auto &e : f)
            if (name == e.n) { *e.p = v; return true; }
        return false;
    }
};

struct popup {
    std::string text;
    float t = 0.f;     // age, s
    col c;
    float x = 0.f;     // screen offset
};

enum class phase { countdown, play, crashed, over };

struct runStats {
    double score = 0.0, distance = 0.0, topKmh = 0.0, time = 0.0, oppositeTime = 0.0;
    int nearMisses = 0, bestCombo = 0, crashes = 0, checkpoints = 0;
    double wheelieTime = 0.0, maxWheelie = 0.0;  // s with the front up, highest angle (rad)
    int loopOuts = 0;
    int scrapes = 0;  // glancing side contacts forgiven (see sideSwipe)
};

struct game {
    // set up
    gameMode mode = gameMode::endless;
    const environment *env = nullptr;
    trafficCatalogue *cat = nullptr;
    sfx *fx = nullptr;
    std::unique_ptr<playerVehicle> pv;
    vmodel pmodel;
    float speedScale = 1.f;   // traffic speed and score thresholds, scaled for slow vehicles
    float hsKmh = 100.f;      // "high speed": close overtakes count above this
    float startKmh = 70.f;

    // state
    trafficSystem traffic;
    phase ph = phase::countdown;
    double pz = 0.0, z0 = 0.0;
    mutable int apTarget = -1;  // the autopilot: the lane it is cutting across to (-1: none)
    float px = laneX(2), latV = 0.f, yaw = 0.f, lean = 0.f, steerVis = 0.f, wheelA = 0.f;
    // handling (see update): the steering as the wheel sees it, the tyres' grip, the accelerations
    // the body feels, and the body's heading and pitch springs
    float steerIn = 0.f;      // -1..1, ramped from the on/off keys
    // a bike's roll (see handling): the lean toward +x (lean is its negative, as drawn), its rate, and
    // the lean the rider is asking for
    float roll = 0.f, rollRate = 0.f, rollGoal = 0.f;
    bool manualSteer = false; // steering setting (pause screen): full lock at any speed, no grip matching
    bool noTraffic = false;   // the menu's Free Ride setting: an empty road
    bool handbrake = false;   // held this frame (and the run is live)
    bool drifting = false;    // the body points well off its path (the tail out)
    chassis ch;               // the vehicle's axles (chassisFor)
    float slipF = 0.f, slipR = 0.f;  // the axles' slip angles, rad
    float aDrive = 0.f;       // the simulation's acceleration along the road (drive, less the brakes and drag), m/s^2
    float vEnd = 0.f;         // the speed after last frame's knocks (to measure aDrive from)
    bool wheelspin = false;   // the driven wheels asked for more than they grip
    float rearUse = 0.f, frontUse = 0.f;  // drive force against the axle's grip
    bool tractionControl = true;  // the setting (pause screen): cuts the power before the wheels spin
    bool stabilityControl = true; // the setting (pause screen): brakes single wheels to hold the tail in line (ESC)
    float tcCut = 1.f;        // traction control's throttle factor
    float tcPedal = 0.f;      // the rider's throttle as traction control last let it open (see update)
    bool tcActive = false;
    bool escActive = false;   // stability control braking a wheel this frame
    float steerAng = 0.f;     // the front wheels' angle, rad (steerIn x the lock allowed at this speed)
    float vFwd = 0.f;         // speed along the road, m/s (< 0: going back down it)
    int travel = 1;           // which way along the road we are going: +1 up it, -1 back down (with some hysteresis)
    // the guard rails: contact this frame, how hard we hit them, and the smoothed scrape (sound, sparks)
    float wallImpact = 0.f;   // m/s into the rail at a hit this frame (0: none)
    int wallSide = 0;         // -1 / +1: the rail we are touching (0: none)
    float scrape = 0.f;       // 0..1
    float sparkDebt = 0.f;    // sparks owed to the scrape's rate
    struct spark { float x, y; double z; float vx, vy, vz, life, age; };
    std::vector<spark> sparks;
    std::mt19937 sparkRng{99};
    float psi = 0.f;          // heading of the path relative to the road, rad (+ toward +x, PI: back down
                              // it): it turns at aLat / v and stays where it is when the wheel is straight
    float mu = 1.f;           // tyre x road peak friction coefficient
    float aLat = 0.f;         // lateral acceleration the tyres give, m/s^2 (+ toward +x)
    float aLong = 0.f;        // longitudinal, from the engine simulation's speed (smoothed), m/s^2
    float gripUse = 0.f;      // share of the available grip asked for (> 1: sliding)
    bool sliding = false;
    float slide = 0.f;        // 0..1, smoothed: how hard the tyres are sliding (squeal, scrub)
    float yawRate = 0.f, pitch = 0.f, pitchRate = 0.f;
    double vPrev = 0.0;
    // wheelies (bikes): the front's lift about the rear tyre's contact patch, rad, and its rate.
    // wheelieAssist is the rider's setting for the simulator's wheelie control (V)
    bool wheelieAssist = true;
    float wheelie = 0.f, wheelieRate = 0.f;
    float wheelieRun = 0.f;   // s of the current wheelie (scored when it lands)
    bool loopedOut = false;
    // the clutch in manual (see clutchAndStarter)
    bool clutchLaunch = false;  // bikes' auto clutch: letting it out to pull away
    bool stallShown = false;
    double lastMsgTime = 0.0;   // the drivetrain's last message shown as a popup
    float countdown = 3.f;
    float crashT = 0.f, shake = 0.f, spin = 0.f, spinV = 0.f;
    int combo = 0;
    float comboT = 0.f;
    float timeLeft = 0.f;
    double nextCheckpoint = 0.0;
    float oppositeShow = 0.f, highSpeedShow = 0.f;
    bool opposite = false;
    std::vector<popup> pops;
    runStats st;
    std::string overReason;
    double lastCountBeep = 4.0;
    controls lastIn;
    float hornCool = 0.f;

    static constexpr double CHECKPOINT_M = 2000.0;

    float halfL() const { return pmodel.L / 2; }
    float halfW() const { return pmodel.W / 2; }
    // the player's footprint as drawn: turned by its heading (and a crash's spin)
    float heading() const { return yaw + spin; }
    // half extents of that footprint along the road's axes (across: x, along: z)
    float extentX() const { float h = heading(); return halfW() * std::fabs(std::cos(h)) + halfL() * std::fabs(std::sin(h)); }
    float extentZ() const { float h = heading(); return halfW() * std::fabs(std::sin(h)) + halfL() * std::fabs(std::cos(h)); }

    void say(const std::string &s, col c, float x = 0.f) { pops.push_back({s, 0.f, c, x}); }

    // a new run with the loaded vehicle
    void begin(std::uint32_t seed) {
        ph = phase::countdown;
        countdown = 3.f;
        lastCountBeep = 4.0;
        st = {};
        pops.clear();
        combo = 0; comboT = 0.f; crashT = 0.f; shake = 0.f; spin = spinV = 0.f; swipeCool = 0.f;
        px = laneX(2); latV = 0.f; apTarget = -1; apChanges = apCuts = apAborts = 0; yaw = 0.f; lean = 0.f;
        roll = rollRate = rollGoal = 0.f;
        leanHold = 1.f;
        coastDecel = ebcPedal = brakeSqueeze = leanUse = 0.f;
        steerIn = steerAng = psi = aLat = aLong = gripUse = slide = 0.f;
        keyGrip = -1.f;
        handbrake = drifting = wheelspin = tcActive = false;
        slipF = slipR = aDrive = rearUse = frontUse = 0.f;
        tcCut = 1.f; tcPedal = 0.f; recN = recHead = 0;
        ch = chassisFor(pv->type ? pv->type->id : "", pv->isBike());
        vEnd = static_cast<float>(pv->speed());
        vFwd = wallImpact = scrape = sparkDebt = 0.f;
        travel = 1;
        wallSide = 0;
        sparks.clear();
        sliding = false;
        yawRate = pitch = pitchRate = 0.f;
        wheelie = wheelieRate = wheelieRun = 0.f;
        loopedOut = false;
        fallen = false;
        clutchLaunch = stallShown = false;
        mu = GRIP_BOOST * tyreGrip(pv->type ? pv->type->id : "", pv->isBike()) * roadGrip(env ? env->grip : 1.f);
        pv->setGrip(mu);
        pv->setCorneringDrag(0.0);
        overReason.clear();
        bool slow = pv->type && std::string(pv->type->id) == "mxking";
        speedScale = slow ? 0.62f : 1.f;
        hsKmh = 100.f * speedScale;
        startKmh = slow ? 50.f : 70.f;
        pv->preroll(startKmh);
        pz = z0 = pv->sim.drive.distance;
        vPrev = pv->speed();
        vEnd = static_cast<float>(pv->speed());
        aDrive = 0.f;
        pv->sim.drive.wheelieControl = wheelieAssist;
        lastMsgTime = pv->sim.time;
        traffic.cat = cat;
        traffic.reset(mode == gameMode::twoWay, speedScale, seed);
        // traffic already on the road ahead
        if (!emptyRoad()) {
            for (double z = pz + 70.0; z < pz + 520.0; z += 26.0)
                for (int k = 0; k < 2; k++) traffic.spawn(std::uniform_int_distribution<int>(0, LANES - 1)(traffic.rng), z + traffic.uni(-6.f, 6.f), static_cast<float>(pv->speed()));
        }
        for (trafficCar &c : traffic.cars) c.relPrev = c.z - pz;
        timeLeft = mode == gameMode::timeTrial ? 60.f : 0.f;
        nextCheckpoint = CHECKPOINT_M;
    }

    // the tyres grip GRIP_BOOST more than the vehicle's own figure (tyreGrip), and a slippery road
    // only takes half of what its grip figure says (snow 0.5 -> 0.75, desert 0.85 -> 0.93)
    static constexpr float GRIP_BOOST = 1.25f;
    static float roadGrip(float g) { return 0.5f + 0.5f * g; }

    bool emptyRoad() const { return mode == gameMode::freeRide && noTraffic; }

    float density() const {
        if (emptyRoad()) return 0.f;
        double km = st.distance / 1000.0;
        float base = mode == gameMode::twoWay ? 16.f : 18.f;
        if (mode == gameMode::freeRide) base = 14.f;
        return std::min(base + static_cast<float>(km) * 3.f, base + 12.f);
    }

    int laneOf(float x) const {
        int l = static_cast<int>(std::floor((x + ROAD_HALF) / LANE_W));
        return std::clamp(l, 0, LANES - 1);
    }

    // the autopilot (demo, tests). Each lane is judged by time: how long we could keep our speed in
    // it before having to brake, looking at every vehicle ahead in it (not only the first: one closing
    // on a slower one ahead counts at that one's speed), capped at a horizon. It moves to the lane
    // worth the most, cutting across several at once when every lane crossed stays clear for as long
    // as the move takes at this speed, and finishes a move it started unless it really closes.
    apConfig ap;
    mutable int apChanges = 0, apCuts = 0, apAborts = 0;  // for the tests
    static constexpr float AP_LOOK = 540.f;  // traffic spawns up to ~520 m ahead
    struct laneRoom {
        float dist = AP_LOOK, closing = 0.f, need = 0.f;  // the vehicle with the least slack (the brakes)
        float time = 0.f;       // s we can keep our speed in this lane, up to the horizon
        float vCap = 1e9f;      // m/s: the slowest car going our way we would catch within the horizon (1e9: none)
        bool oncoming = false;  // that vehicle comes toward us: braking alone won't clear it
        bool blocked = false;   // something alongside, or coming up fast behind: can't move there
        bool alongside = false; // something right beside us: can't move there even to escape
        float slack() const { return dist - need; }
    };
    // the brakes we plan with: the vehicle's own (capped by the road's grip, see setGrip), with a margin
    float apDecel() const { return ap.brakeFrac * static_cast<float>(pv->gripBrake); }
    float stopDist(float closing) const { return closing > 0.f ? closing * closing / (2.f * apDecel()) + closing * 0.5f + 6.f : 6.f; }
    // the sideways speed full steering asks for (handling), and so how long moving dx across takes
    float latCap(float v) const {
        return (pv->isBike() ? 5.5f : 4.6f) * std::clamp(v / 14.f, 0.f, 1.f) / (1.f + std::max(v - 25.f, 0.f) / 150.f);
    }
    float moveTime(float dx, float v) const { return std::fabs(dx) / std::max(latCap(v), 0.5f) + 0.4f; }
    // the distance we need to a vehicle: to brake down to its speed, or for an oncoming one (which
    // keeps coming however hard we brake) whichever is more, braking or the time to get out of its lane
    float needFor(float closing, bool oncoming, float v) const {
        float n = stopDist(closing);
        return oncoming ? std::max(n, closing * moveTime(LANE_W, v) * ap.oncomingK + 20.f) : n;
    }
    // mine: the lane we are centred in (nothing can be alongside there). occupied: one we are partly
    // in already, where a car coming up behind no longer blocks it, only what is beside us does.
    // tBehind: how long we will be moving into it, for a faster car coming up from behind.
    laneRoom roomIn(int lane, float v, bool mine, bool occupied, float tBehind) const {
        return roomAt(laneX(lane), 0.9f, v, mine, occupied, tBehind);
    }
    // the same for a strip of road centred at x: what is within margin of touching us there
    laneRoom roomAt(float x, float margin, float v, bool mine, bool occupied, float tBehind) const {
        laneRoom r;
        struct ahead { float gap, v; bool oncoming; };
        ahead a[64];
        int n = 0;
        float least = 1e9f;
        for (const trafficCar &t : traffic.cars) {
            // in the lane: it would touch us driving down the lane's middle (with a margin for hugging the line)
            // where it is, the lane it is sliding into and the one it is indicating for all count
            float reach = t.model->W / 2 + halfW() + margin;
            bool near = std::fabs(t.x - x) < reach || (!t.wrecked && (std::fabs(laneX(t.lane) - x) < reach || std::fabs(laneX(t.toLane) - x) < reach));
            if (!near) continue;
            float rel = static_cast<float>(t.z - pz);
            float gap = std::fabs(rel) - t.model->L / 2 - halfL();
            if (rel < 0.f || gap < 3.f) {
                if (!mine && gap < 3.f) r.blocked = r.alongside = true;
                if (!occupied && t.dir > 0 && t.v > v && gap < (t.v - v) * tBehind + ap.behindMargin) r.blocked = true;
                if (rel < 0.f) continue;
            }
            float closing = t.dir > 0 ? v - t.v : v + t.v;
            float need = needFor(closing, t.dir < 0, v);
            if (gap - need < least) { least = gap - need; r.dist = gap; r.closing = closing; r.need = need; r.oncoming = t.dir < 0; }
            if (n < 64) a[n++] = {gap, t.v, t.dir < 0};
        }
        // the time: nearest first, but a car's speed is the slowest it will catch up with in the horizon
        std::sort(a, a + n, [](const ahead &p, const ahead &q) { return p.gap < q.gap; });
        float H = ap.horizon, tmin = H, vNext = 1e9f, gNext = 0.f;
        for (int i = n - 1; i >= 0; i--) {
            float closing;
            if (a[i].oncoming) closing = v + a[i].v;
            else {
                float ve = a[i].v;
                if (vNext < ve && gNext - a[i].gap < (ve - vNext) * H) ve = vNext;
                vNext = ve; gNext = a[i].gap;
                closing = v - ve;
            }
            if (closing > 0.05f) {
                float tc = (a[i].gap - needFor(closing, a[i].oncoming, v)) / closing;
                tmin = std::min(tmin, tc);
                if (!a[i].oncoming && tc < H) r.vCap = std::min(r.vCap, v - closing);
            }
        }
        r.time = std::max(tmin, -H);
        return r;
    }
    controls autopilot() const {
        controls c;
        float v = static_cast<float>(pv->speed());
        int cur = laneOf(px);
        int occLo = laneOf(px - halfW() - 0.3f), occHi = laneOf(px + halfW() + 0.3f);
        std::array<laneRoom, LANES> room;
        std::array<float, LANES> tReach;  // s until we are in (or through) each lane
        for (int l = 0; l < LANES; l++) {
            tReach[l] = moveTime(laneX(l) - px, v);
            room[l] = roomIn(l, v, l == cur, l >= occLo && l <= occHi, tReach[l] + 1.f);
        }
        // near-miss chances: slower cars ahead we will pass within the horizon count for the lanes beside them
        std::array<int, LANES> chances{};
        if (ap.nearBonus > 0.f && v * 3.6f > hsKmh * 0.9f)
            for (const trafficCar &t : traffic.cars) {
                float rel = static_cast<float>(t.z - pz);
                if (t.dir < 0 || t.wrecked || rel < 5.f || t.v > v - 3.f || rel > (v - t.v) * ap.horizon) continue;
                int tl = laneOf(t.x);
                if (tl > 0) chances[tl - 1]++;
                if (tl < LANES - 1) chances[tl + 1]++;
            }
        auto value = [&](int l) {
            if (room[l].blocked) return -1e9f;
            float s = room[l].time - ap.laneCost * static_cast<float>(std::abs(l - cur)) + ap.nearBonus * static_cast<float>(std::min(chances[l], 2));
            s -= ap.speedK * std::max(v - room[l].vCap, 0.f);  // stuck behind a slow car there, however far off
            if (traffic.dirOf(l) < 0) {
                // two-way: oncoming lanes only when worth it, the far one more (two lanes to get back across)
                int deep = 0;
                for (int m = l; m < LANES && traffic.dirOf(m) < 0; m++) deep++;
                s -= ap.oncomingCost + ap.deepCost * static_cast<float>(deep - 1);
            }
            return s;
        };
        auto step = [&](int to) { return to > cur ? 1 : -1; };
        auto pathOpen = [&](int to, bool escape = false) {
            for (int l = cur + step(to); l != to + step(to); l += step(to))
                if (escape ? room[l].alongside : room[l].blocked) return false;
            return true;
        };
        bool danger = room[cur].oncoming && room[cur].slack() < 0.f;  // oncoming, too close in our lane
        // a lane we only cross (not stay in) needs to stay clear just for the time we are in it
        auto ttc = [&](int l) { return std::max(room[l].dist, 0.f) / std::max(room[l].closing, 0.5f); };  // s to contact
        auto crossOk = [&](int l) { return room[l].dist - 6.f > std::max(room[l].closing, 0.f) * (tReach[l] + 0.5f); };
        // a new move: the target must stay clear for longer than the move takes and every lane crossed
        // for as long as we are in it. A move under way is only given up when it really closes.
        auto reachable = [&](int to, bool underWay) {
            if (underWay) {
                // keep going unless the lanes ahead of the move are worse than staying put
                if (!pathOpen(to, true)) return false;
                for (int l = cur + step(to); l != to; l += step(to))
                    if (!crossOk(l)) return false;
                return room[to].slack() > std::min(0.f, room[cur].slack());
            }
            if (!pathOpen(to)) return false;
            if (traffic.dirOf(to) < 0 && v * 3.6f < ap.oncomingMinKmh * speedScale) return false;
            if (room[to].slack() <= 5.f || room[to].time < tReach[to] + 0.5f) return false;
            for (int l = cur + step(to); l != to; l += step(to))
                if (!crossOk(l)) return false;
            return true;
        };
        int target = cur;
        if (apTarget >= 0 && apTarget != cur) {
            if (reachable(apTarget, true)) target = apTarget;
            else apAborts++;
        }
        float best = value(target);
        for (int l = 0; l < LANES; l++)
            if (l != target && value(l) > best + ap.switchGain && reachable(l, false)) { best = value(l); target = l; }
        // oncoming traffic too close in our lane: braking won't save it, so get out, to the best lane
        // not blocked alongside even if it is tight there (the brakes deal with that)
        if (target == cur && danger) {
            float bv = -1e30f;
            for (int l = 0; l < LANES; l++) {
                // only somewhere safer: more time before we would hit something there than here, and
                // more than the move takes
                if (l == cur || !pathOpen(l, true) || ttc(l) < std::max(ttc(cur) + 0.5f, tReach[l] + 0.5f)) continue;
                bool crossing = true;
                for (int m = cur + step(l); m != l; m += step(l)) crossing = crossing && crossOk(m);
                if (!crossing) continue;
                float vl = room[l].slack() > 0.f ? 1e6f + value(l) : room[l].slack();
                if (vl > bv) { bv = vl; target = l; }
            }
        }
        if (target != cur && target != apTarget) {
            apChanges++;
            if (std::abs(target - cur) >= 2) apCuts++;
        }
        apTarget = target != cur ? target : -1;
        // overtaking: hug the line toward a slower car alongside for a near miss
        float aim = laneX(target);
        if (target == cur && v * 3.6f > hsKmh)
            for (const trafficCar &t : traffic.cars) {
                float rel = static_cast<float>(t.z - pz);
                int tl = laneOf(t.x);
                if (t.dir > 0 && std::abs(tl - cur) == 1 && rel > 0.f && rel < ap.hugRange && t.v < v - 3.f) {
                    // pass it with hugGap of clearance, but stay mostly in our lane
                    float side = t.x > px ? 1.f : -1.f;
                    float want = t.x - side * (t.model->W / 2 + halfW() + ap.hugGap);
                    aim = std::clamp(want, laneX(cur) - 1.3f, laneX(cur) + 1.3f);
                    break;
                }
            }
        // the steering asks for a sideways speed (see handling) in proportion to how far off the line
        // we are, so a long cut runs at full sideways speed and eases in at the end without overshooting
        c.steer = std::clamp(ap.steerK * (aim - px) / std::max(latCap(v), 0.5f), -1.f, 1.f);
        if (pv->isBike() && !manualSteer && v > 6.f) {
            // a bike's keys ask for a lean, and the lean for a sideways acceleration (see handling): so
            // that sideways speed is reached through the lean that accelerates toward it
            float latWant = c.steer * std::max(latCap(v), 0.5f);
            float aWant = ap.bikeLatK * (latWant - latV);
            c.steer = std::clamp(std::atan(aWant / 9.81f) / std::max(leanLimit(), 0.1f), -1.f, 1.f);
            // (the lean asked for is capped at leanHold: more steer there only holds it)
        }
        // the speed: set by what is in our path, where we are and where we are steering to (and during
        // a move the next lane we go into), not by a car beside us we are passing close
        laneRoom path = roomAt(px, 0.4f, v, true, true, 0.f);
        const laneRoom *br = &path;
        laneRoom toward = roomAt(aim, 0.4f, v, true, true, 0.f);
        auto consider = [&](const laneRoom &r) { if (r.slack() < br->slack()) br = &r; };
        consider(toward);
        if (target != cur) consider(room[cur + step(target)]);
        c.gas = br->dist > br->need * ap.gasK + 10.f;
        c.brake = br->dist < br->need;
        if (danger && target != cur && v < 14.f) { c.brake = false; c.gas = true; }  // escaping: speed to steer out with
        if (pv->kmh() > ap.liftKmh && br->dist < ap.liftDist) c.gas = false;  // very fast cars: keep some margin
        for (int l = std::max(cur - 1, 0); l <= std::min(cur + 1, LANES - 1) && c.gas; l++)
            if (!room[l].oncoming && room[l].closing > ap.maxClosing && room[l].dist < stopDist(room[l].closing) * 1.5f) c.gas = false;
        if (wheelie > 0.35f || (wheelie > 0.2f && wheelieRate > 0.6f)) c.gas = false;  // ride a wheelie, don't loop it
        return c;
    }

    // ---- handling: the lateral side of the vehicle (the engine simulation does the longitudinal) ----
    // A two-axle (single-track) model. The body has a heading (yaw) and a rotation rate, its path a
    // direction (psi) the simulation's speed runs along; the difference is the body's slip angle.
    // Each axle's tyres see their own slip angle (the front's less the steering) and push sideways
    // along a curve that peaks at chassis::slipPeak and falls off a little past it, up to what that
    // axle can grip: mu times its load (the static split, shifted forward under braking and back under
    // power), less the force it already passes along the road (drive on the driven wheels, braking by
    // the bias, a locked rear under the handbrake). The sideways forces turn the path; their moment
    // about the centre of mass turns the body. So a front that runs out first understeers, a rear
    // that runs out first (lifting or braking mid-turn, too much power, the handbrake) lets the tail
    // come round, and opposite lock catches it. The engine's drive beyond the driven axle's grip is
    // wheelspin: lost (the simulator's wheels can't spin, so the speed it would have made is taken off)
    // and leaving that axle no sideways grip; traction control cuts the throttle before that. Below a
    // walking pace the car just follows its wheels. The keys are on/off, so the wheel turns in at a
    // finite rate and comes back faster. The body rolls / leans and pitches with the accelerations. The
    // car can turn all the way round; the guard rails are walls (see railEffects).
    float wheelbase() const {
        float lo = 0.f, hi = 0.f;
        for (const vec3 &w : pmodel.wheels) { lo = std::min(lo, w.z); hi = std::max(hi, w.z); }
        return hi - lo > 0.5f ? hi - lo : pmodel.L * 0.6f;
    }
    // the sideways grip the tyres have left: the friction circle, mu * g, less what braking or
    // accelerating uses (less again while sliding, and with the front wheel up)
    float availGrip() const {
        float muG = mu * 9.81f;
        float avail = std::sqrt(std::max(muG * muG - aLong * aLong, 0.f));
        if (sliding && !leanSteers()) avail *= 0.85f;  // (a leaned bike past its grip falls instead: see handling)
        avail = std::max(avail, 0.2f * muG);  // some steering is always left
        if (wheelie > 0.05f) avail *= 0.35f;  // front wheel in the air: only the rear tyre and body lean
        return avail;
    }
    float keyGrip = -1.f;  // the grip the steering is matched to: availGrip(), followed with a driver's lag
    // the most front-wheel angle the keys give at speed v: up to the vehicle's lock, and at speed just
    // inside the grip there is (as the driver last felt it), so holding a key turns as hard as the tyres
    // allow without sliding. Grip that goes faster than the driver can follow (braking or flooring it
    // mid-turn, a wheelie) still breaks them loose; a slide eases off enough to catch it
    float steerLock(float v) const {
        float lock = fullLock();
        if (manualSteer) return lock;  // the driver's own hands: full lock is full lock, at any speed
        float grip = keyGrip > 0.f ? keyGrip : availGrip();
        float aKeys = (sliding ? 0.8f : 0.92f) * grip;  // full keys ask for this sideways, m/s^2
        // the path's curve (the two axles slip about as much as each other, so that is the wheels' angle)
        return std::min(lock, std::atan(wheelbase() * aKeys / std::max(v * v, 1.f)));
    }
    // the most lean the keys ask for: as far as the grip (as the rider last felt it) holds
    float leanLimit() const { return std::atan(0.8f * (keyGrip > 0.f ? keyGrip : availGrip()) / 9.81f); }
    // a bike steering by its lean (see handling): not in manual steering, nor lying on its side
    bool leanSteers() const { return pv->isBike() && !manualSteer && !fallen; }
    float leanHold = 1.f;     // rad: the lean its tyres can hold this moment (see handling)
    float coastDecel = 0.f;   // m/s^2: its slowing other than the brakes (engine braking, drag), for its aids
    float ebcPedal = 0.f;     // its engine-brake control: the throttle held open when leaned (see handling)
    float leanUse = 0.f;      // a bike's lean against what its tyres hold (> 1: sliding), smoothed for the HUD
    float brakeSqueeze = 0.f; // 0..1: how far its brake lever is squeezed on (the key ramps it, see update)
    static constexpr float BRAKE_RAMP = 0.12f; // s for the brake key to squeeze a bike's brakes fully on
    static constexpr float ROLL_QUICK = 1.5f;  // how much quicker than its natural rate the rider tips a bike in
    // the grip its aids keep beyond what holds the lean (the rest stands it back up)
    static inline const float ROLL_MARGIN = 1.3f;
    // the sideways pull its axles give together, frame balanced (see handling), accelerating at
    // aL m/s^2 (> 0: driving the rear, < 0: braking by the bias)
    float holdAt(float aL) const {
        float g = 9.81f, L = wheelbase(), b = ch.frontW * L, a = L - b;
        float nF = std::max(0.f, g * b / L - aL * ch.cogH / L), nR = std::max(0.f, g * a / L + aL * ch.cogH / L);
        float fxF = aL < 0.f ? -aL * ch.brakeFront : 0.f, fxR = aL < 0.f ? -aL * (1.f - ch.brakeFront) : aL;
        auto side = [&](float n, float fx) { float m = mu * n; return std::sqrt(std::max(m * m - fx * fx, 0.f)); };
        return std::min(side(nF, fxF) * L / b, ch.rearGrip * side(nR, fxR) * L / a);
    }
    // the hardest it can drive (sign +1) or brake (-1) leaned this far and keep that margin
    float leanedLimit(float rollAbs, float sign) const {
        float need = ROLL_MARGIN * 9.81f * std::tan(std::min(rollAbs, 1.2f));
        float lo = 0.f, hi = mu * 9.81f;
        for (int k = 0; k < 12; k++) {
            float d = 0.5f * (lo + hi);
            (holdAt(sign * d) >= need ? lo : hi) = d;
        }
        return lo;
    }
    float fullLock() const { return pv->isBike() ? 0.45f : 0.6f; }  // rad: ~26 / ~34 degrees at the road wheel
    static inline const float RAIL_X = ROAD_HALF + 0.9f - 0.07f;  // the rails' inner face (see the renderer's rails)
    static constexpr float RAIL_KEEP = 0.85f;   // a hit on the rail keeps at least this share of the speed
    static constexpr float RAIL_DRAG = 1.5f;    // m/s^2 scraping along it
    static constexpr float RAIL_BOUNCE = 1.5f;  // m/s: the most a hit glances off it with

    // the rails: a bang and a burst of sparks at a hit, a grinding loop and a stream of them while scraping
    void railEffects(float dt, float v) {
        if (wallSide != 0) {
            if (wallImpact > 1.2f) {
                float s = std::min(wallImpact / 8.f, 1.f);
                if (fx) fx->play(fx->railHitB, 45.f + 55.f * s, 0.85f + 0.3f * s);
                emitSparks(static_cast<int>(12 + 50 * s), v);
                scrape = std::max(scrape, 0.4f + 0.6f * s);
            }
            // pressed against it (steering in, or the hit's slide along it)
            if (v > 2.f) scrape = std::max(scrape, std::min(1.f, 0.35f + v / 45.f));
            // and the steel's friction against the bodywork slows us (about 0.15 g while pressed on it)
            if (v > 1.f && (ph == phase::play || ph == phase::countdown)) pv->knock(std::max(0.f, 1.f - RAIL_DRAG * dt / v));
        } else {
            scrape = std::max(0.f, scrape - dt * 5.f);  // a short tail as it comes off
        }
        if (scrape > 0.05f && v > 2.f && lastSide != 0) {
            sparkDebt += dt * 140.f * scrape * std::min(1.f, v / 20.f);
            int n = static_cast<int>(sparkDebt);
            sparkDebt -= n;
            emitSparks(n, v);
        }
        if (wallSide != 0) lastSide = wallSide;
        else if (scrape <= 0.f) lastSide = 0;
        // the sparks fly, fall, bounce off the road and burn out
        for (spark &p : sparks) {
            p.age += dt;
            p.vy -= 9.81f * dt;
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            p.z += p.vz * dt;
            if (p.y < 0.f) { p.y = 0.f; p.vy *= -0.35f; p.vx *= 0.6f; p.vz *= 0.6f; }
        }
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const spark &p) { return p.age > p.life; }), sparks.end());
    }
    int lastSide = 0;  // the rail the scrape is on (kept through its tail)
    void emitSparks(int n, float v) {
        if (lastSide == 0 && wallSide == 0) return;
        int side = wallSide != 0 ? wallSide : lastSide;
        if (sparks.size() > 600) return;
        // from the corner of the footprint that touches the rail
        float h = heading(), fx_ = std::sin(h), fz = std::cos(h), rx = std::cos(h), rz = -std::sin(h);
        float bz = 0.f, best = -1e9f;
        for (float a : {-1.f, 1.f})
            for (float b : {-1.f, 1.f}) {
                float cx = fx_ * a * halfL() + rx * b * halfW(), cz = fz * a * halfL() + rz * b * halfW();
                if (cx * side > best) { best = cx * side; bz = cz; }
            }
        std::uniform_real_distribution<float> u(0.f, 1.f);
        for (int i = 0; i < n; i++) {
            spark p;
            p.x = side * RAIL_X - side * 0.05f;
            p.y = 0.2f + 0.5f * u(sparkRng);
            // along the side touching it when we are lined up with it, else from the corner
            p.z = pz + (std::fabs(std::sin(h)) < 0.25f ? (u(sparkRng) * 2.f - 1.f) * halfL() * 0.9f : bz);
            // thrown back off the rail, up, and along with the car (less of its speed, sprayed behind)
            p.vx = -side * (0.5f + 2.5f * u(sparkRng));
            p.vy = 0.8f + 3.5f * u(sparkRng);
            p.vz = vFwd * (0.35f + 0.45f * u(sparkRng)) + (u(sparkRng) - 0.5f) * 4.f;
            p.life = 0.25f + 0.5f * u(sparkRng);
            p.age = 0.f;
            sparks.push_back(p);
        }
    }

    // the body's angle off its path (+: the nose to +x of where it is going)
    float bodySlip() const { return std::atan2(std::sin(yaw - psi), std::cos(yaw - psi)); }

    // the tyres' sideways force for a slip angle, per unit mass, toward -slip: rising to `cap` at the
    // peak slip angle and falling to 90% of it well past (a sliding tyre grips a little less)
    float tyre(float slip, float cap) const {
        float x = std::fabs(slip) / ch.slipPeak;
        float f = x < 1.f ? x * (2.f - x) : 1.f - 0.1f * std::min(1.f, (x - 1.f) / 2.f);
        return (slip > 0.f ? -1.f : 1.f) * cap * f;
    }

    void handling(float dt, float steerGoal, float v, bool hbIn = false) {
        const float g = 9.81f;
        bool bike = pv->isBike();
        bool live = ph == phase::play || ph == phase::countdown;
        // v is the simulation's signed speed (negative reversing: the travel runs along -psi). sp is
        // its size, for everything that only asks how fast
        const float sp = std::fabs(v);

        float rate = (steerGoal * steerIn < 0.f || std::fabs(steerGoal) < std::fabs(steerIn)) ? 8.f : 4.f;
        steerIn += std::clamp(steerGoal - steerIn, -rate * dt, rate * dt);
        float avail = availGrip();
        // the driver feels the grip change over ~0.3 s; a slide is felt at once (and eased off)
        if (keyGrip <= 0.f || sliding) keyGrip = std::min(keyGrip > 0.f ? keyGrip : avail, avail);
        keyGrip += (avail - keyGrip) * std::min(1.f, dt / 0.3f);
        float lockNow = steerLock(v);
        // opposite lock: steering against a slide (toward the path) gets as much as the slide's angle
        // and a little more, to catch it
        float slipNow = bodySlip();
        handbrake = live && hbIn && sp > 0.5f;
        if (!bike) {
            if (steerIn * slipNow < 0.f) lockNow = std::max(lockNow, std::min(fullLock(), std::fabs(slipNow) + 0.05f));
            if (handbrake) lockNow = std::max(lockNow, 0.6f * fullLock());  // yanking it round on purpose
        } else {
            // manual steering's bars: at speed they only turn as far as the grip's curve and a little
            // slip (a degree or two at 100 km/h)
            lockNow = std::min(lockNow, std::atan(wheelbase() * mu * g / std::max(v * v, 1.f)) + 0.03f);
        }
        steerAng = steerIn * lockNow;

        // A bike turns by leaning (unless manual steering turns its bars directly, on the tyre model
        // below, the lean following the turn). The keys ask for a lean, up to what the tyres can hold,
        // and the bars are turned to get it there, which is countersteering: to lean right the front
        // first steers left, the tyres pull the wheels out from under the bike and it falls into the
        // turn; the bars then turn in just enough to hold that lean. Its tyres run at a degree or two
        // of slip, so the path is the bars' own curve (v^2 tan(steer) / wheelbase) up to what the
        // tyres give, and the frame follows it. The lean is an inverted pendulum: gravity pulls it
        // further over, the cornering pull stands it up. At a walking pace, and with the front wheel
        // up, the bars steer directly and the lean only follows the turn.
        bool leanSteer = leanSteers();
        float leanS = leanSteer ? std::clamp((v - 3.f) / 3.f, 0.f, 1.f) * std::clamp(1.f - (wheelie - 0.03f) / 0.05f, 0.f, 1.f) : 0.f;
        float rollLever = 1.15f * ch.cogH;  // the roll's pendulum length: the centre of mass's height and the bike's inertia
        // how quickly it tips in (a damped spring toward the lean asked for): a quick, short sport
        // bike faster than a long, heavy cruiser
        float rollW = ROLL_QUICK * 6.5f * std::sqrt(2.6f / std::max(wheelbase() + 1.2f, 1.f)), rollZ = 0.85f;
        // the roll: the lean steering's, or (where the lean doesn't steer) following the cornering as
        // a car's roll does
        // Braking leaned over stands a bike up: the front tyre's contact patch sits off to the side of
        // the steering axis when leaned, so its braking force turns the bars into the turn and lifts
        // the bike, and it runs wide. Modelled as a roll torque from the front brake's share of the
        // braking, damped by the steering; the rider (the controller) doesn't cancel it, so even with grip to spare a braking
        // bike holds a little less lean, and where the brakes take the grip the lean needed it stands
        // up instead of falling in
        float frontBraking = pv->brake ? ch.brakeFront * std::max(0.f, -aDrive) : 0.f;
        // aFollow: the sideways pull the walking-pace roll follows. In the blend between the two
        // (leanS 0..1) that is the bars' own pull, not the countersteer's: the countersteer pulls the
        // other way first, and a roll following it leans the bike away from the turn, so the lean
        // controller countersteers harder and it locks into turning the wrong way
        auto rollStep = [&](float aSide, float hs, float aFollow) {
            if (!bike || fallen) return;
            if (leanS > 0.f) {
                rollRate += (g * std::sin(roll) - aSide * std::cos(roll) - BRAKE_STAND_UP * frontBraking * (std::sin(roll) + BRAKE_DAMP * rollRate)) / rollLever * hs;
                roll += rollRate * hs;
            }
            if (leanS < 1.f) {
                float follow = std::clamp(std::atan(aFollow / g), -0.9f, 0.9f);
                float k = std::min(1.f, hs * 8.f * (1.f - leanS));
                float prev = roll;
                roll += (follow - roll) * k;
                rollRate = leanS * rollRate + (1.f - leanS) * (roll - prev) / std::max(hs, 1e-4f);
            }
        };

        // the axles: where the centre of mass sits between them, and the loads on them (per unit mass)
        float L = wheelbase(), b = ch.frontW * L, a = L - b;  // a: centre of mass to the front axle, b: to the rear
        float k2 = 0.9f * a * b;                              // yaw inertia / mass (radius of gyration squared)
        float muG = mu * g;
        float aL = std::clamp(aLong, -muG, muG);
        float nF = std::max(0.f, g * b / L - aL * ch.cogH / L), nR = std::max(0.f, g * a / L + aL * ch.cogH / L);
        if (wheelie > 0.05f) { nR += nF * 0.9f; nF *= 0.1f; }  // the front wheel up: the rear carries it
        // what each axle passes along the road: the drive (on the driven wheels) or the brakes (by the bias)
        float driveF = 0.f, driveR = 0.f, fxF = 0.f, fxR = 0.f;
        if (aDrive > 0.f) {
            float rearShare = ch.drive == driveLayout::fwd ? 0.f : ch.drive == driveLayout::rwd ? 1.f : ch.awdRear;
            driveF = aDrive * (1.f - rearShare);
            driveR = aDrive * rearShare;
        } else {
            fxF = -aDrive * ch.brakeFront;
            fxR = -aDrive * (1.f - ch.brakeFront);
        }
        // wheelspin: drive beyond an axle's grip is lost, and that axle is all used up along the road
        float spinF = std::max(0.f, driveF - mu * nF), spinR = std::max(0.f, driveR - mu * nR);
        wheelspin = live && (spinF + spinR) > 0.3f && sp > 0.5f;
        fxF = std::max(fxF, std::min(driveF, mu * nF));
        fxR = std::max(fxR, std::min(driveR, mu * nR));
        if (spinF > 0.f) fxF = mu * nF;
        if (spinR > 0.f) fxR = mu * nR;
        if (live && sp > 0.5f && spinF + spinR > 0.f) pv->knock(std::max(0.f, 1.f - SPIN_LOSS * (spinF + spinR) * dt / sp));
        if (handbrake) fxR = 0.95f * mu * nR;  // locked: nearly all of the rear's grip goes along the road
        auto sideCap = [&](float n, float fx) { float m = mu * n; return std::sqrt(std::max(m * m - fx * fx, 0.01f * m * m)); };
        float capF = sideCap(nF, fxF), capR = handbrake ? 0.3f * mu * nR : ch.rearGrip * sideCap(nR, fxR);
        if (handbrake && sp > 1.f) pv->knock(std::max(0.f, 1.f - fxR * dt / sp));  // the locked rears brake
        // the most a bike can corner: what the two tyres give with the frame's turning balanced (front
        // x a = rear x b), so a light front under power, or a light rear braking, limits it. The keys
        // ask for at most 80% of the lean that holds (a lean past it falls in)
        float hold = std::min(avail, std::min(capF * L / std::max(b, 0.1f), capR * L / std::max(a, 0.1f)));
        if (bike) {
            leanHold += (std::atan(0.8f * hold / g) - leanHold) * std::min(1.f, dt / 0.03f);
            rollGoal = leanSteer ? steerIn * std::min(leanLimit(), leanHold) : 0.f;
        }
        const float directAng = steerAng;
        float kinUse = 0.f, lastFF = 0.f, lastFR = 0.f, leanUseNow = 0.f;
        if (leanSteer) slipF = slipR = 0.f;

        // sub-steps: the tyres' forces change fast against the body's motion
        const int N = 8;
        float h = dt / N;
        float aPerp = 0.f, aAlong = 0.f, escUse = 0.f;
        // stability control (with traction control): braking single wheels gives a yaw moment that
        // keeps the body turning with its path, so the tail can't run away (not while the handbrake is held)
        bool esc = stabilityControl && live && !handbrake && v > 6.f;
        const float escMax = ESC_POWER * 0.35f * mu * g * 0.8f / k2;  // rad/s^2: one wheel braked at ~0.35 g (x ESC_POWER), half a track out
        float vt = std::max(sp, 0.5f);
        const float vs = v < 0.f ? -vt : vt;  // signed: a sideways pull turns the path the other way reversing
        float lowS = std::clamp((sp - 1.5f) / 3.f, 0.f, 1.f);  // 0: walking pace, the car follows its wheels
        for (int i = 0; i < N; i++) {
            if (leanSteer) {
                // the bike: the roll acceleration that brings the lean to the goal, the sideways pull
                // that gives it against gravity, and the bars' angle for that pull at this speed
                float ang = directAng;
                float aAsk = 0.f;  // the pull the controller asks for, before the grip caps it
                if (leanS > 0.f) {
                    // the roll rate toward the goal (a damped spring's), no faster than can be stopped
                    // there: leaning further, by the pull the tyres have beyond what the goal's lean
                    // takes; standing up, gravity does the stopping
                    float e = rollGoal - roll;
                    float stopA = 8.f;
                    if (e * rollGoal > 0.f) {
                        float gl = std::fabs(rollGoal);
                        stopA = std::max(0.5f, 0.7f * (hold * std::cos(gl) - g * std::sin(gl)) / rollLever);
                    }
                    float rateWant = std::clamp(rollW / (2.f * rollZ) * e, -std::sqrt(2.f * stopA * std::fabs(e)), std::sqrt(2.f * stopA * std::fabs(e)));
                    float want = 2.f * rollZ * rollW * (rateWant - rollRate);
                    float aNeed = (g * std::sin(roll) - rollLever * want) / std::max(std::cos(roll), 0.3f);
                    aAsk = aNeed;
                    aNeed = std::clamp(aNeed, -hold, hold);
                    ang = std::clamp(std::atan(L * aNeed / std::max(v * v, 1.f)), -fullLock(), fullLock());
                }
                steerAng = leanS * ang + (1.f - leanS) * directAng;
                float aKin = v * v * std::tan(steerAng) / L;
                if (!live && v < 0.5f) aKin = 0.f;
                float aSide = std::clamp(aKin, -hold, hold);
                // working the tyres: the pull, or the lean's own need when that is more (leaned past the grip)
                kinUse = std::max(kinUse, std::max(std::fabs(aSide), g * std::fabs(std::tan(std::min(std::fabs(roll), 1.4f)))) / std::max(hold, 0.1f));
                psi += aSide / vt * h;
                // Leaned further than the tyres hold (the power, the brakes or the engine braking took the
                // grip): they slide rather than let go at once. Up to SLIDE_HOLD past their grip the
                // sliding holds the bike up, but the path only gets the grip (it runs wide) and the rear
                // steps out, the faster the further past it is; ease off and the grip comes back, the
                // bike stands up and the rear tucks back in. Keep it on and the rear comes round past
                // BIKE_FALL_SLIP: a lowside. Far past the grip it falls in at once
                // (what the lean needs of the tyres: less what the braking's stand-up holds it with)
                float need = std::max(0.f, g - BRAKE_STAND_UP * frontBraking) * std::tan(std::clamp(roll, -1.4f, 1.4f));
                float over = leanS > 0.f ? std::fabs(need) - hold : 0.f;
                // (measured against at least half the tyres' usual grip, so a grip that collapses at
                // once, as the power lifts the front, still leaves time to roll off)
                float slideBase = std::max(hold, 0.5f * mu * g);
                float held = over > 0.f ? std::copysign(std::min(over, SLIDE_HOLD * slideBase), need) : 0.f;
                // Just holding the lean leaves its roll balanced, neither standing up nor falling in, so
                // a lean still growing as the slide began would carry on to BIKE_FALL_LEAN. The rider
                // easing off (asking for less lean than it has, which the grip cap leaves the bars no
                // pull for) gets that extra from the sliding tyres, within the same SLIDE_HOLD, and the
                // bike stands back up
                float heldRoll = held;
                if (over > 0.f && aAsk * need > 0.f && std::fabs(aAsk) - hold > over)
                    heldRoll = std::copysign(std::min(std::fabs(aAsk) - hold, SLIDE_HOLD * slideBase), need);
                leanUseNow = std::max(leanUseNow, leanS > 0.f ? std::fabs(need) / std::max(hold, 0.1f) : 0.f);
                // the frame follows its path (a slip it was knocked into, or a slide caught, dies away)
                if (over > 0.f) yawRate = aSide / vt + SLIDE_YAW * held / slideBase;
                else yawRate = aSide / vt - 5.f * bodySlip();
                yaw += yawRate * h;
                // (the bars' pull, as the keys turn them, for the walking-pace roll: see rollStep)
                float aDirect = (!live && v < 0.5f) ? 0.f : std::clamp(v * v * std::tan(directAng) / L, -hold, hold);
                rollStep(aSide + heldRoll, h, leanS > 0.f ? aDirect : aSide + heldRoll);
                lastFF = aSide * b / L;
                lastFR = aSide * a / L;
                aPerp += aSide / N;
                continue;
            }
            float cd = std::cos(steerAng), sd = std::sin(steerAng);
            float beta = bodySlip();
            float u = v * std::cos(beta), w = -v * std::sin(beta);  // the body's forward and rightward speeds
            float uu = std::max(std::fabs(u), 2.f);
            float dirU = u >= 0.f ? 1.f : -1.f;
            slipF = std::atan2(w + a * yawRate, uu) - steerAng * dirU;
            slipR = std::atan2(w - b * yawRate, uu);
            float fF = tyre(slipF, capF), fR = tyre(slipR, capR);
            lastFF = fF; lastFR = fR;
            if (!live && v < 0.5f) fF = fR = 0.f;
            float fy = fF * cd + fR;                                // sideways on the body
            float rdot = (a * fF * cd - b * fR) / k2;               // turning it
            if (esc) {
                float pathRate = fy * std::cos(beta) / vt;
                float e = std::clamp(-3.f * (yawRate - pathRate) - 4.f * beta, -escMax, escMax);
                if (std::fabs(beta) > 0.03f || std::fabs(yawRate - pathRate) > 0.1f) { rdot += e; escUse += std::fabs(e) / escMax / N; }
            }
            float cb = std::cos(beta), sb = std::sin(beta);
            float perp = fy * cb, along = -fy * sb - fF * sd * cb;  // across and along the path
            psi += perp / vs * h;
            yawRate += rdot * h;
            if (lowS < 1.f) {
                // at a walking pace the slip angles mean little: the body turns with its wheels and the
                // path follows the body
                float rk = sp * std::tan(steerAng) / L * dirU;  // (u tan / L: the nose-wise speed)
                yawRate = lowS * yawRate + (1.f - lowS) * rk;
                psi += bodySlip() * (1.f - lowS) * std::min(1.f, h * 10.f);
            }
            yaw += yawRate * h;
            rollStep(perp, h, perp);
            aPerp += perp / N;
            aAlong += along / N;
        }
        // the engine pushes along the nose, but the simulation puts its drive along the path: with the
        // body off its path the push's sideways part turns the path toward the nose (power holds a
        // drift) and the rest of it goes (a car facing back brakes its backward slide with the throttle)
        {
            float beta = bodySlip();
            float push = std::max(0.f, std::min(aDrive, mu * g));
            if (live && push > 0.f && v > 0.5f && std::fabs(beta) > 0.02f) {
                psi += push * std::sin(beta) / vt * dt;
                pv->knock(std::max(0.f, 1.f - push * (1.f - std::cos(beta)) * dt / v));
                aPerp += push * std::sin(beta);
            }
            // stopped with the nose the wrong way: it sets off along the nose
            if (sp < 0.8f && std::cos(beta) < 0.f) psi = yaw;
        }
        aLat = aPerp;
        escActive = escUse > 0.05f;
        if (escUse > 0.f && sp > 1.f) pv->knock(std::max(0.f, 1.f - 0.35f * mu * g * escUse * dt / sp));  // the braked wheel (costing no more for ESC_POWER)
        // the driven axles' grip used, along and across together (the friction circle)
        if (!handbrake) {
            float lastF = lastFF, lastR = lastFR;
            rearUse = std::hypot(std::max(0.f, driveR), lastR) / std::max(ch.rearGrip * mu * nR, 0.1f);
            frontUse = std::hypot(std::max(0.f, driveF), lastF) / std::max(mu * nF, 0.1f);
        }
        // how hard the tyres work: the larger slip angle against their peak
        gripUse = std::max(std::fabs(slipF), std::fabs(slipR)) / ch.slipPeak;
        if (leanSteer) gripUse = kinUse;  // the bike: the curve the bars ask for against what the tyres give
        leanUse += (leanUseNow - leanUse) * std::min(1.f, dt * 15.f);
        // a slide past the grip shakes it (a wobble through the bars)
        if (live && leanUseNow > 1.f) shake = std::max(shake, 0.06f + 0.25f * std::min(1.f, (leanUseNow - 1.f) / SLIDE_HOLD));
        if (!sliding && gripUse > 1.05f && sp > 8.f) sliding = true;  // (not the scrub of full lock at a crawl)
        else if (sliding && (gripUse < 0.9f || sp < 6.f)) sliding = false;
        if (handbrake && sp > 4.f) sliding = true;
        drifting = live && sp > 5.f && std::fabs(bodySlip()) > 0.12f;
        // a bike can't slide far: past ~30 degrees off its path it goes down, and leaned over past
        // what any grip could hold it falls
        if (bike && ph == phase::play && v > 4.f && std::fabs(bodySlip()) > BIKE_FALL_SLIP) lowside(v);
        else if (bike && ph == phase::play && v > 4.f && std::fabs(roll) > BIKE_FALL_LEAN) lowside(v, true);

        // keep the angles within a turn of the road (the body's heading moves with the path's)
        if (std::fabs(psi) > PI) {
            float turn = (psi > 0.f ? 2.f : -2.f) * PI;
            psi -= turn;
            yaw -= turn;
        }
        latV = v * std::sin(psi);
        px += latV * dt;
        // the guard rails (their face is RAIL_X out): the footprint's corners, as turned, stay off them
        float edge = RAIL_X - extentX();
        wallImpact = 0.f;
        wallSide = 0;
        if ((px < -edge && latV < 0.f) || (px > edge && latV > 0.f)) {
            // into the rail: the speed into it goes (but no more than RAIL_KEEP of it), the car is lined
            // up along it (up or down the road), and a real hit glances off it a little
            wallSide = px > 0.f ? 1 : -1;
            wallImpact = std::fabs(latV);
            float along = std::cos(psi) >= 0.f ? 0.f : (psi > 0.f ? PI : -PI);
            if (live && v > 1.f) pv->knock(std::max(RAIL_KEEP, std::fabs(std::cos(psi))));
            float away = wallImpact > 1.f ? std::asin(std::min(std::min(RAIL_BOUNCE, 0.3f * wallImpact) / std::max(sp, 1.f), 0.5f)) : 0.f;
            float psiNew = along + (std::cos(psi) >= 0.f ? -1.f : 1.f) * wallSide * away;
            yaw += psiNew - psi;
            psi = psiNew;
            latV = v * std::sin(psi);
            yawRate *= 0.5f;
            rollRate = 0.f;  // (a bike: the knock stops its roll where it is)
        }
        px = std::clamp(px, -edge, edge);

        // the squeal and the scrub: a little near the peak, fully past it
        float slideGoal = live && sp > 6.f ? std::clamp((gripUse - 0.8f) / 0.2f, 0.f, 1.f) * 0.35f + (sliding ? 0.65f * std::min(1.f, gripUse - 0.8f) : 0.f) : 0.f;
        if (wheelspin) slideGoal = std::max(slideGoal, 0.6f);
        slide += (slideGoal - slide) * std::min(1.f, dt * 10.f);
        pv->setCorneringDrag(live ? std::max(0.f, -aAlong) + (0.03f + 0.2f * slide) * std::fabs(aLat) : 0.0);

        // traction control: cut the throttle as a driven axle nears its grip (the drive and the cornering
        // together), and hard when the tail steps out under power (for next frame's pedal)
        float use = std::max(driveR > 0.2f ? rearUse : 0.f, driveF > 0.2f ? frontUse : 0.f);
        bool tailOut = ch.drive != driveLayout::fwd && std::fabs(slipR) > 1.05f * ch.slipPeak && driveR > 0.3f && !handbrake;
        // a bike's (lean-aware) traction control also cuts the drive as the lean nears what the tyres
        // can hold under it: the power takes weight off the front, so it can't stand the bike back up
        if (bike && leanS > 0.f && driveR > 0.3f) {
            float leanAhead = std::max({std::fabs(roll), std::fabs(rollGoal), std::fabs(roll + rollRate * 0.3f)});
            use = std::max(use, 0.88f * driveR / std::max(leanedLimit(leanAhead, 1.f), 0.3f));
        }
        if (tractionControl && live && (use > 0.88f || tailOut)) tcCut = std::max(0.f, tcCut - dt * (tailOut ? 10.f : 6.f) * (1.f + 4.f * std::max(0.f, use - 0.88f)));
        else tcCut = std::min(1.f, tcCut + dt * 2.f);
        tcActive = tractionControl && tcCut < 0.97f;
        // and its cornering ABS: braking leaned over gets only the grip the lean leaves, as the
        // brakes would otherwise take what holds it up (without it, grabbing the brakes mid-corner lowsides)
        if (bike) {
            double cap = 1e9;
            // The engine braking and drag slow it too, and what they take comes off the brakes' share
            // (some braking is always left). Measured all the time, as the slowing less what the
            // brakes applied: a downshift while braking makes more of it
            float braked = pv->brake ? static_cast<float>(pv->sim.drive.P.brakeDecel) : 0.f;
            coastDecel += (std::max(0.f, -aDrive - braked) - coastDecel) * std::min(1.f, dt / 0.15f);
            // (for the lean it has, or where its roll is carrying it: not the goal, which with the key
            // held is near the limit and would leave it no brakes)
            float leanAhead = std::max(std::fabs(roll), std::fabs(roll + rollRate * 0.3f));
            float slowMax = leanedLimit(leanAhead, -1.f);
            if (tractionControl && leanS > 0.f) cap = std::max(slowMax - coastDecel, 0.3f);
            // And its engine-brake control: leaned over, the engine braking the rear too hard cracks
            // the throttle open a little (for next frame's pedal). Judged on the engine braking alone,
            // not the brakes' slowing (that is the ABS's to limit: opening the throttle would fight
            // the rider's braking), and only where it matters, half a m/s^2 over what the lean
            // affords. It only takes the engine braking off, never drives: it opens slowly while the
            // braking (now, not just the smoothed coastDecel, which trails it by 0.15 s) is still too
            // much, holds once it is within what the lean affords, and shuts at once if it pulls. (Its
            // throttle passes traction control's cut, so a drive it overshot into, in 1st at high revs,
            // went unchecked: pulse after pulse pushed the lean over.)
            float engBrakeNow = std::max(0.f, -aDrive - braked);
            float ebcAllowed = 0.85f * slowMax;
            float ebcRate = -4.f;
            if (!(tractionControl && live && leanS > 0.f) || aDrive > 0.f) ebcRate = -8.f;
            else if (coastDecel > ebcAllowed + 0.5f && engBrakeNow > ebcAllowed + 0.5f) ebcRate = 1.f;
            else if (engBrakeNow > ebcAllowed) ebcRate = 0.f;
            ebcPedal = std::clamp(ebcPedal + dt * ebcRate, 0.f, 0.3f);
            // the brake key squeezes the lever on over BRAKE_RAMP s, from a light touch, rather than
            // grabbing it (let go, it is off at once)
            cap = std::min(cap, pv->gripBrake * (0.15 + 0.85 * brakeSqueeze));
            pv->capBrakes(cap);
        }

        // a bike leans as its roll (above); a car rolls out of the turn
        if (bike && !fallen) lean = -roll;
        else {
            float leanGoal = fallen ? fallSide * 1.45f : std::clamp(aLat * 0.009f, -0.08f, 0.08f);  // a fallen bike: down on its side
            lean += (leanGoal - lean) * std::min(1.f, dt * (bike ? 8.f : 6.f));
        }
        // nose dives under braking, squats under power, on a soft spring (a little bounce)
        float pitchGoal = std::clamp(-aLong * (bike ? 0.004f : 0.007f), -0.06f, 0.08f);
        float wP = 9.f, zP = 0.35f;
        pitchRate += (wP * wP * (pitchGoal - pitch) - 2.f * zP * wP * pitchRate) * dt;
        pitch += pitchRate * dt;

        steerVis += (steerAng - steerVis) * std::min(1.f, dt * 10.f);
    }

    std::string crashInfo;

    // ---- crash recorder ---------------------------------------------------------------------------
    // The last CRASH_REC frames of what the handling did, printed (to stderr, and appended to
    // crashes.log) when a crash or lowside happens, to see what led up to it
    struct crashSample {
        float t, kmh, rpm, pedal, steerKey, steerIn, roll, rollGoal, leanHold, leanUse, gripUse, aDrive, aLong, aLat,
            tcCut, ebcPedal, slip, slipR, wheelie, px, wallImpact;
        int gear, wallSide;
        bool gas, brake, sliding, wheelspin, tcActive;
    };
    static constexpr int CRASH_REC = 120;  // 2 s at 60 fps
    std::array<crashSample, CRASH_REC> rec{};
    int recN = 0, recHead = 0;
    void recordFrame() {
        crashSample &r = rec[recHead];
        r = {static_cast<float>(st.time), static_cast<float>(pv->kmh()), static_cast<float>(pv->rpm()), static_cast<float>(pv->pedal), lastIn.steer, steerIn,
             roll, rollGoal, leanHold, leanUse, gripUse, aDrive, aLong, aLat, tcCut, ebcPedal, bodySlip(), slipR, wheelie, px, wallImpact,
             pv->gear(), wallSide, lastIn.gas, pv->brake, sliding, wheelspin, tcActive};
        recHead = (recHead + 1) % CRASH_REC;
        recN = std::min(recN + 1, CRASH_REC);
    }
    void dumpCrash() const {
        std::string out;
        char line[400];
        const auto &d = pv->sim.drive;
        std::snprintf(line, sizeof line, "==== CRASH: %s\n%s, %s gearbox, TC %s, ESC %s, wheelie control %s, grip mu %.2f, steering %s\n", crashInfo.c_str(),
                      pv->type ? pv->type->name : "?", gearboxTag().c_str(), tractionControl ? "on" : "off", stabilityControl ? "on" : "off", d.wheelieControl ? "on" : "off", mu,
                      manualSteer ? "manual" : "assisted");
        out += line;
        out += "     t   km/h gr   rpm keys  pedal steer/in    roll   goal  hold  lean  grip  aDrv  aLng  aLat  tcCut ebc  slip slipR whly    px  rail flags\n";
        for (int k = 0; k < recN; k++) {
            const crashSample &r = rec[(recHead - recN + k + CRASH_REC) % CRASH_REC];
            const float D = 57.2958f;
            std::snprintf(line, sizeof line,
                          "%6.2f %6.1f %2d %5.0f %c%c%c%c %5.2f %+5.2f/%+5.2f %+6.1f %+6.1f %5.1f %5.2f %5.2f %+5.1f %+5.1f %+5.1f  %4.2f %3.2f %+5.1f %+5.1f %4.1f %+5.2f %s%s%s%s%s\n",
                          r.t, r.kmh, r.gear, r.rpm, r.gas ? 'W' : '-', r.brake ? 'S' : '-', r.steerKey < -0.01f ? 'A' : '-', r.steerKey > 0.01f ? 'D' : '-',
                          r.pedal, r.steerKey, r.steerIn, r.roll * D, r.rollGoal * D, r.leanHold * D, r.leanUse, r.gripUse, r.aDrive, r.aLong, r.aLat,
                          r.tcCut, r.ebcPedal, r.slip * D, r.slipR * D, r.wheelie * D, r.px,
                          r.wallSide ? (r.wallImpact > 0.f ? "HIT  " : "touch") : "     ", r.sliding ? " SLIDE" : "", r.wheelspin ? " SPIN" : "",
                          r.tcActive ? " TC" : "", "");
            out += line;
        }
        out += "(roll/goal/hold, slip, slipR, wheelie in degrees; lean = lean need / tyre hold, > 1 sliding; grip = tyre use; a* in m/s^2)\n";
        std::fputs(out.c_str(), stderr);
        if (std::FILE *f = std::fopen("crashes.log", "a")) {
            std::fputs(out.c_str(), f);
            std::fputs("\n", f);
            std::fclose(f);
        }
    }
    // ---- gearbox modes and the clutch -----------------------------------------------------------
    // T: automatic <-> manual. The simulator's manual starts in neutral (a bike then needs the clutch
    // lever to select a gear); on the move that just leaves you coasting, so the game keeps the
    // vehicle in the gear that suits the road speed.
    void setAutomatic(bool a) {
        auto &d = pv->sim.drive;
        double now = pv->sim.time;
        d.setAutomatic(a, pv->rpm(), now);
        if (!a && std::fabs(d.v) > 1.0) {
            d.gear = d.targetGear = d.pickGear();
            d.clutch = 1.0;
            d.say(std::string(d.dctOn() ? "MANUAL DCT (" : "MANUAL (") + std::to_string(d.gear) + ")", now);
        }
        clutchLaunch = false;
    }

    // T: a car goes automatic -> manual DCT (the default manual: no clutch needed) -> manual with the
    // clutch (Left Shift) -> automatic; a bike automatic <-> manual. Z still swaps DCT and clutch in
    // a car's manual.
    void cycleGearbox() {
        auto &d = pv->sim.drive;
        double now = pv->sim.time;
        if (d.automatic) {
            if (!d.P.bike) d.dct = true;
            setAutomatic(false);
        } else if (!d.P.bike && d.dct) {
            d.setDct(false, now);
            d.say("MANUAL + CLUTCH: hold Shift to shift and pull away", now);
        } else {
            setAutomatic(true);
        }
    }
    // the gauge's label for the box
    std::string gearboxTag() const {
        const auto &d = pv->sim.drive;
        if (d.automatic) return d.sport ? "AUTO SPORT" : "AUTO";
        return d.dctOn() ? "DCT" : "MANUAL";
    }

    // The clutch, every frame before the simulation steps. Left Shift holds it in, in manual (a car in
    // manual NORMAL needs it to change gear and pull away, Z; DCT and automatic work it themselves).
    // Bikes in manual have no DCT in the simulator, so when Shift isn't held the game works the lever
    // for them at low speed: in at a standstill or with the throttle shut, out once the revs are up
    // on the throttle (it slips in at the simulator's release rate), and in again if the engine is
    // about to stall, and once stopped it clicks down to 1st. Shift on its own lets you slip it or dump
    // it yourself (and stall it).
    // A stalled engine restarts on the starter as soon as the clutch is in or the box is in neutral.
    bool bikeAutoClutch() {
        const auto &d = pv->sim.drive;
        if (d.gear == 0) { clutchLaunch = false; return false; }
        double rpm = pv->rpm(), idle = pv->sim.P.idleRpm;
        if (std::fabs(d.v) < 3.0) {
            if (pv->pedal < 0.05) clutchLaunch = false;
            else if (!clutchLaunch && rpm > idle + 1800.0) clutchLaunch = true;
            if (clutchLaunch && rpm < idle + 400.0) clutchLaunch = false;
            return !clutchLaunch;
        }
        clutchLaunch = false;
        return pv->pedal < 0.05 && rpm < idle * 1.15;
    }
    void clutchAndStarter(const controls &in) {
        auto &sim = pv->sim;
        auto &d = sim.drive;
        bool held = in.clutch && !d.automatic;
        bool autoIn = !d.automatic && d.P.bike && bikeAutoClutch();
        d.clutchPedal = held || autoIn;
        // stopped on the auto clutch: click down to 1st, like the cars' DCT (hold Shift to choose yourself)
        if (autoIn && !held && d.gear > 1 && std::fabs(d.v) < 0.5 && d.clutch < 0.1 && d.qsPhase == 0) {
            d.gear = d.targetGear = 1;
            d.say("1", sim.time);
        }
        bool canCrank = d.gear == 0 || d.clutch < 0.2 || d.boxWorksClutch();
        sim.starter = sim.stalled && canCrank;
        if (sim.stalled && !canCrank && !stallShown) {
            say("STALLED: hold Shift (clutch) to restart", rgb(255, 120, 80));
            stallShown = true;
        }
        if (!sim.stalled) stallShown = false;
        // the gearbox's advice in manual (a refused shift, the clutch), as a popup
        if (d.messageTime > lastMsgTime) {
            lastMsgTime = d.messageTime;
            const std::string &m = d.message;
            bool useful = m.find("refused") != std::string::npos || m.find("clutch") != std::string::npos ||
                          m.find("stop the") != std::string::npos || m.rfind("MANUAL", 0) == 0 || m.rfind("AUTOMATIC", 0) == 0;
            if (useful && (!d.automatic || m.rfind("AUTOMATIC", 0) == 0)) {
                std::string s = m;
                for (const char *k : {"hold C ", "Hold C ", "pull C "}) {
                    auto p = s.find(k);
                    if (p != std::string::npos) s.replace(p + std::strlen(k) - 2, 1, "Shift");
                }
                say(s, rgb(200, 220, 255));
            }
        }
    }

    // ---- wheelies (bikes) ----------------------------------------------------------------------
    // The bike and rider pivot about the rear tyre's contact patch. Driving force (the simulation's
    // acceleration) lifts the front through the centre of mass's height; gravity pulls it back down
    // through its distance ahead of the rear axle. Those two are set so the front just lifts at the
    // acceleration the simulator's wheelie control holds the bike to (P.wheelieAccel, ~1.05 g), so
    // with the control on (the default) it stays down, and off (V) a strong bike lifts in the low
    // gears. Past the balance point gravity helps instead: hold it there and it loops over. Easing
    // the throttle (engine braking, drag) or the brake brings it down; a gear change dips it.
    static constexpr float WHEELIE_COG_H = 0.70f;  // m, bike and rider centre of mass above the road
    float wheelieLiftAccel() const {
        double a = pv->sim.drive.P.wheelieAccel;
        return static_cast<float>(a > 0.0 ? a : 1.05 * 9.81);
    }
    float wheelieBalance() const { return std::atan(wheelieLiftAccel() / 9.81f); }  // rad: CoG over the rear patch
    // rad: past this it's over. Well beyond the balance point, so a rider can stand it up vertical, but
    // there gravity is pulling it over and only the brake (or rolling off) brings it back
    static constexpr float WHEELIE_LOOP = 95.f * 3.14159265f / 180.f;

    void wheelies(float dt, float v) {
        const float g = 9.81f, h = WHEELIE_COG_H, b = h * wheelieLiftAccel() / g;
        const float inertia = b * b + h * h + 0.6f;  // about the patch, per kg (gyration ~0.75 m: bike, rider, spinning rear wheel)
        bool live = ph == phase::play;
        if (loopedOut) {
            // over it goes: the front keeps rising, then the wreck drops back flat
            float goal = crashT < 0.35f ? WHEELIE_LOOP + 0.25f : 0.f;
            wheelie += (goal - wheelie) * std::min(1.f, dt * (crashT < 0.35f ? 6.f : 2.5f));
            wheelieRate = 0.f;
            return;
        }
        float a = live ? aLong : std::min(aLong, 0.f);
        float c = std::cos(wheelie), sn = std::sin(wheelie);
        float moment = a * (h * c + b * sn) - g * (b * c - h * sn);  // per kg, nose up
        float acc = (moment - 2.f * wheelieRate) / inertia;  // damped by the rider's body and the suspension
        if (wheelie <= 0.f && acc <= 0.f) {
            // on both wheels: a hard landing bounces a little
            if (wheelieRate < -1.5f) { shake = std::max(shake, std::min(0.5f, -wheelieRate * 0.08f)); wheelieRate *= -0.15f; }
            else wheelieRate = 0.f;
            wheelie = 0.f;
        } else {
            wheelieRate += acc * dt;
            wheelie = std::max(0.f, wheelie + wheelieRate * dt);
            if (wheelie <= 0.f && wheelieRate < -1.5f) { shake = std::max(shake, std::min(0.5f, -wheelieRate * 0.08f)); wheelieRate *= -0.15f; }
            else if (wheelie <= 0.f) wheelieRate = 0.f;
        }
        if (!live) return;

        st.maxWheelie = std::max(st.maxWheelie, static_cast<double>(wheelie));
        if (wheelie > 0.12f) {
            st.wheelieTime += dt;
            wheelieRun += dt;
        } else if (wheelie < 0.03f && wheelieRun > 0.f) {
            // landed: a wheelie of a second or more scores (100 points a second, more past 30 degrees)
            if (wheelieRun >= 1.f && mode != gameMode::freeRide && mode != gameMode::timeTrial && v * 3.6f > 50.f * speedScale) {
                int pts = static_cast<int>(wheelieRun * (st.maxWheelie > 0.52 ? 150.f : 100.f));
                st.score += pts;
                char buf[64];
                std::snprintf(buf, sizeof buf, "WHEELIE %.1f s  +%d", wheelieRun, pts);
                say(buf, rgb(120, 255, 140));
                if (fx) fx->play(fx->chimeB, 60.f, 1.2f);
            }
            wheelieRun = 0.f;
        }
        if (wheelie > WHEELIE_LOOP) loopOut();
    }

    static constexpr float SLIDE_HOLD = 0.8f;   // a bike's tyres sliding hold up a lean this far past their grip (see handling)
    static constexpr float SLIDE_YAW = 2.f;     // rad/s the rear steps out at, at that limit (less, the less past it)
    static constexpr float BRAKE_STAND_UP = 3.f;   // the stand-up torque per front braking (see handling), x the centre of mass's height
    static constexpr float BRAKE_DAMP = 0.35f;     // s: the steering geometry's damping of it, so it stands up without swinging past
    static constexpr float BIKE_FALL_LEAN = 1.22f;  // rad (70 degrees): leaned further than this a bike goes down
    static constexpr float BIKE_FALL_SLIP = 0.87f;  // rad (50 degrees): a bike's rear sliding further than this goes down
    static constexpr float SPIN_LOSS = 0.5f;        // the share of the drive past the grip that wheelspin takes off the speed
    static constexpr float ESC_POWER = 2.f;         // stability control's yaw moment against its usual one-wheel braking
    bool fallen = false;  // the bike is lying on its side (after a lowside)
    float fallSide = 1.f;
    // the bike's rear slid out past the point of no return: down it goes, sliding on its side
    void lowside(float v, bool overLeaned = false) {
        crashInfo = "lowsided at " + std::to_string(static_cast<int>(v * 3.6f)) + " km/h, " +
                    (overLeaned ? "leaned over " + std::to_string(static_cast<int>(std::fabs(roll) * 57.3f)) + " degrees"
                                : "sliding " + std::to_string(static_cast<int>(std::fabs(bodySlip()) * 57.3f)) + " degrees");
        shake = 1.f;
        if (fx) fx->play(fx->crashB);
        // it falls toward the inside of the slide (the side the path turns to), or the way it leans
        fallSide = overLeaned ? (roll > 0.f ? -1.f : 1.f) : (bodySlip() > 0.f ? 1.f : -1.f);
        if (mode == gameMode::freeRide) {
            // keep riding: picked back up, upright, pointing where it is going, most of the speed gone
            pv->knock(0.35);
            yaw = psi;
            yawRate = 0.f;
            roll = rollRate = 0.f;
            say("LOWSIDE!", rgb(255, 80, 60));
            st.crashes++;
            return;
        }
        st.crashes++;
        fallen = true;
        ph = phase::crashed;
        crashT = 0.f;
        overReason = "LOWSIDE";
    }

    void loopOut() {
        st.loopOuts++;
        shake = 1.f;
        if (fx) fx->play(fx->crashB);
        crashInfo = "looped out at " + std::to_string(static_cast<int>(pv->kmh())) + " km/h";
        if (mode == gameMode::freeRide) {
            // keep riding: back on both wheels, most of the speed gone
            wheelie = wheelieRate = wheelieRun = 0.f;
            pv->knock(0.35);
            say("LOOPED IT!", rgb(255, 80, 60));
            return;
        }
        st.crashes++;
        loopedOut = true;
        ph = phase::crashed;
        crashT = 0.f;
        spinV = (latV >= 0.f ? 1.f : -1.f) * 1.5f;
        overReason = "LOOPED OUT";
    }
    // the player's hitbox against the footprint as drawn, and how deep a contact must go to count
    static constexpr float HIT_W = 0.85f, HIT_L = 0.92f, HIT_DEPTH = 0.1f;
    static constexpr float SWIPE_DEPTH = 0.6f;   // m: a side contact shallower than this is only a scrape
    float swipeCool = 0.f;                       // s: a scrape just happened (the next contacts only part us)

    // ---- contacts with other vehicles: rigid boxes on the road (game/rigid.hpp) --------------------
    // The rules decide what a contact counts as (a scrape, a crash); the motion after it is one
    // impulse at the contact point between the two boxes, with their masses and turning inertia
    static constexpr float TOUCH_V = 1.5f;     // m/s closing: slower than this, a shallow contact is only a nudge
    // the player as a box at the origin of the road-relative frame (z = 0 at pz)
    rigid::body myBody() const {
        rigid::body b;
        float v = static_cast<float>(pv->speed());
        b.x = px;
        b.h = heading();
        b.vx = v * std::sin(psi);
        b.vz = v * std::cos(psi);
        b.w = yawRate + spinV;
        b.m = static_cast<float>(pv->sim.drive.mass());
        b.hl = HIT_L * halfL();
        b.hw = HIT_W * halfW();
        b.I = rigid::boxInertia(b.m, halfL(), halfW());
        return b;
    }
    // back from the boxes: our speed and path from the impulse, the turn into the body's rate (a car)
    void takeMine(const rigid::body &b, const rigid::body &was) {
        float v = std::hypot(b.vx, b.vz);
        if (v > 0.05f) psi += std::remainder(std::atan2(b.vx, b.vz) - psi, 2.f * PI);  // the path, kept continuous
        pv->setSpeed(v);
        latV = v * std::sin(psi);
        px = std::clamp(b.x, -(RAIL_X - extentX()), RAIL_X - extentX());
        pz += b.z;
        float dw = b.w - was.w;
        if (!pv->isBike()) yawRate += dw;
        else if (ph == phase::play) { yaw = psi; yawRate = 0.f; }  // a bike still ridden is knocked straight
        else spinV += dw;                                           // a crashed one tumbles
    }
    // A glancing contact from the side (lane-changing into a car, or one merging into us) is a scrape,
    // not a crash: it costs the combo and the run goes on (the bump itself is the impulse's).
    // Head-on and rear-end contacts (the overlap deeper along the road than across it), contacts with
    // the body turned well across the road, and deep ones are still crashes. Returns true if forgiven
    bool sideSwipe(trafficCar &t, float rel) {
        float hx = HIT_W * halfW(), hl = HIT_L * halfL(), h = heading();
        float ex = hx * std::fabs(std::cos(h)) + hl * std::fabs(std::sin(h));
        float ez = hx * std::fabs(std::sin(h)) + hl * std::fabs(std::cos(h));
        float ox = t.model->W / 2 + ex - std::fabs(t.x - px);  // how far they overlap across the road
        float oz = t.model->L / 2 + ez - std::fabs(rel);       // and along it
        float across = std::fabs(std::sin(h));                 // 0: lined up with the road, either way
        if (ox > oz || ox > SWIPE_DEPTH || across > 0.5f) return false;
        float side = t.x >= px ? 1.f : -1.f;  // where it is
        // it gives up moving toward us: back to the lane on its own side of the contact
        if ((laneX(t.toLane) - t.x) * side < 0.f || (laneX(t.lane) - t.x) * side < 0.f) {
            int back = laneOf(t.x + side * 0.9f);
            if (traffic.dirOf(back) == t.dir) t.lane = back;
            t.toLane = t.lane;
            t.blink = 0.f;
        }
        if (swipeCool <= 0.f) {
            st.scrapes++;
            combo = 0;
            comboT = 0.f;
            shake = std::max(shake, 0.4f);
            if (fx) fx->play(fx->railHitB, 75.f, 1.1f);
            say("SCRAPE!", rgb(255, 160, 60), side * 140.f);
        }
        swipeCool = 0.5f;
        return true;
    }

    // a crash (the impulse has already thrown both): the run ends, or in Free Ride goes on
    void crash(trafficCar &t, float closing, float kmhBefore, float itKmhBefore) {
        st.crashes++;
        char buf[260];
        std::snprintf(buf, sizeof buf, "hit a %s (dir %d) at dz %.1f dx %.2f, me %.0f km/h latV %.1f, it %.0f km/h, its lane %d->%d; closing %.1f m/s, after: me %.0f km/h, it %.0f km/h spinning %.1f rad/s",
                      t.model->name.c_str(), t.dir, t.z - pz, t.x - px, kmhBefore, latV, itKmhBefore, t.lane, t.toLane, closing, pv->kmh(),
                      std::hypot(t.vx, t.vz) * 3.6, t.spinV);
        crashInfo = buf;
        shake = 1.f;
        if (fx) fx->play(fx->crashB);
        if (mode == gameMode::freeRide) {
            say("CRASH!", rgb(255, 80, 60));
            return;
        }
        ph = phase::crashed;
        crashT = 0.f;
        overReason = "CRASHED";
    }

    // our box against one traffic vehicle: resolve the contact, if any, and apply the rules to it.
    // Returns true if they touched
    bool contactWith(trafficCar &t) {
        double rel = t.z - pz;
        rigid::body me = myBody(), it = trafficBody(t, pz, t.wrecked);
        rigid::contact c = rigid::collide(me, it);
        if (!c.hit) return false;
        // what it counts as, decided on the contact as it came (before the impulse parts them)
        bool live = ph == phase::play;
        bool wreckIt = false, crashed = false;
        float closing = rigid::closingSpeed(me, it, c);
        if (!t.wrecked) {
            // deep, or closing fast (in one frame the impulse parts them, so a hit never gets deeper)
            if (live && (c.depth > HIT_DEPTH || closing > TOUCH_V)) crashed = !sideSwipe(t, static_cast<float>(rel));
            // a crash wrecks it; a scrape never does (it drives on); after the run, any hard knock does
            wreckIt = crashed || (!live && closing > WRECK_HIT);
            if (wreckIt) {
                wreck(t);
                it = trafficBody(t, pz, true);
            }
        }
        float kmhBefore = static_cast<float>(pv->kmh()), itKmhBefore = std::hypot(it.vx, it.vz) * 3.6f;
        rigid::body was = me;
        rigid::resolve(me, it, c, HIT_E, HIT_MU);
        takeMine(me, was);
        takeTrafficBody(t, it, pz);
        if (crashed) crash(t, closing, kmhBefore, itKmhBefore);
        return true;
    }

    void update(float dt, controls in) {
        lastIn = in;
        int crashesBefore = st.crashes;
        for (popup &p : pops) p.t += dt;
        pops.erase(std::remove_if(pops.begin(), pops.end(), [](const popup &p) { return p.t > 1.6f; }), pops.end());
        shake = std::max(0.f, shake - dt * 1.5f);
        hornCool = std::max(0.f, hornCool - dt);
        swipeCool = std::max(0.f, swipeCool - dt);

        float v = static_cast<float>(pv->speed());
        if (ph == phase::countdown) {
            int before = static_cast<int>(std::ceil(countdown));
            countdown -= dt;
            int now = static_cast<int>(std::ceil(countdown));
            if (fx && now != before) {
                if (now > 0) fx->play(fx->beepB);
                else fx->play(fx->goB);
            }
            pv->pedal = pv->cruisePedal(startKmh);
            pv->brake = false;
            if (countdown <= 0.f) ph = phase::play;
        } else if (ph == phase::play) {
            pv->pedal = in.gas ? 1.0 : 0.0;
            if (tractionControl) pv->pedal *= tcCut;
            // a leaned bike's traction control also opens the throttle progressively: the drive builds
            // a tenth of a second behind the pedal, so cutting only what it measures lets a snapped-open
            // throttle take the grip holding the lean before the cut lands. Upright it opens at once;
            // near the lean's limit (no drive to spare, leanedLimit) over most of a second
            if (tractionControl && pv->isBike() && leanSteers() && v > 3.f) {
                float leanAhead = std::max(std::fabs(roll), std::fabs(roll + rollRate * 0.3f));
                float spare = std::clamp(leanedLimit(leanAhead, 1.f) / (0.5f * mu * 9.81f), 0.f, 1.f);
                float open = 1.2f + 20.f * spare * spare;  // pedal per s
                pv->pedal = std::min(pv->pedal, static_cast<double>(tcPedal + open * dt));
            }
            tcPedal = static_cast<float>(pv->pedal);
            if (tractionControl && pv->isBike()) pv->pedal = std::max(pv->pedal, static_cast<double>(ebcPedal));
            // wheelie control also watches the pitch (like a real one's IMU): the simulator's trims the
            // drive to the lift threshold, which in 1st can't stop a front that's already coming up
            if (pv->isBike() && pv->sim.drive.wheelieOn() && wheelie > 0.01f)
                pv->pedal *= std::clamp(1.0 - (wheelie - 0.01) * 12.0, 0.0, 1.0);
            pv->brake = in.brake;
            brakeSqueeze = in.brake ? std::min(1.f, brakeSqueeze + dt / BRAKE_RAMP) : 0.f;
        } else {
            // crashed: off the throttle and on the brakes
            pv->pedal = 0.0;
            pv->brake = true;
            crashT += dt;
            if (ph == phase::crashed && crashT > 2.2f) ph = phase::over;
        }
        clutchAndStarter(in);
        pv->advance(dt);
        v = static_cast<float>(pv->speed());
        // what the simulation did to the speed this step (from where last frame's knocks left it)
        if (dt > 0.f) aDrive += (std::clamp((v - vEnd) / dt, -40.f, 40.f) - aDrive) * std::min(1.f, dt / 0.05f);
        if (dt > 0.f) {
            float aNow = std::clamp(static_cast<float>((v - vPrev) / dt), -30.f, 30.f);
            aLong += (aNow - aLong) * std::min(1.f, dt / 0.12f);
        }
        vPrev = v;
        handling(dt, ph == phase::play ? in.steer : 0.f, v, ph == phase::play && in.handbrake);
        vFwd = v * std::cos(psi);
        if (vFwd < -1.f) travel = -1;
        else if (vFwd > 1.f) travel = 1;
        double dz = vFwd * dt;  // along the road (the rest is across it, in handling)
        pz += dz;
        railEffects(dt, v);
        wheelA += static_cast<float>(v * dt) / pmodel.wheelR;

        if (pv->isBike()) wheelies(dt, v);
        spin += spinV * dt;
        spinV *= std::exp(-1.2f * dt);

        // traffic
        trafficSystem::obstacle me{px, pz, extentZ(), extentX(), vFwd};
        // traffic is kept around us the way we are going (spawning ahead of us, back down the road too)
        traffic.update(dt, pz, std::max(vFwd, 0.f), me, density(), travel > 0 ? pz - 200.0 : -1e18, travel);

        if (ph == phase::play) {
            st.time += dt;
            st.distance = std::max(st.distance, pz - z0);  // the furthest we have got up the road
            st.topKmh = std::max(st.topKmh, pv->kmh());
            double kmh = vFwd * 3.6;  // scores count progress up the road, not the speedometer
            // against the traffic in the lane we are in: an oncoming lane going up the road, or any
            // lane of ours going back down it
            opposite = mode == gameMode::twoWay && traffic.dirOf(laneOf(px)) * travel < 0;
            if (opposite) st.oppositeTime += dt;
            oppositeShow = opposite ? oppositeShow + dt : 0.f;
            highSpeedShow = kmh >= hsKmh ? highSpeedShow + dt : 0.f;
            if (mode != gameMode::freeRide && mode != gameMode::timeTrial && kmh > 50.0 * speedScale) {
                double rate = kmh / 10.0 / speedScale;
                if (kmh >= hsKmh) rate *= 1.5;
                if (opposite) rate *= 2.0;
                st.score += rate * dt;
            }
            if (mode == gameMode::timeTrial) {
                timeLeft -= dt;
                st.score = st.distance;
                if (st.distance >= nextCheckpoint) {
                    nextCheckpoint += CHECKPOINT_M;
                    timeLeft += 30.f;
                    st.checkpoints++;
                    say("CHECKPOINT  +30 s", rgb(120, 220, 255));
                    if (fx) fx->play(fx->chimeB);
                }
                if (timeLeft <= 0.f) {
                    timeLeft = 0.f;
                    ph = phase::over;
                    overReason = "TIME UP";
                }
            }
            comboT -= dt;
            if (comboT <= 0.f) combo = 0;
        } else {
            oppositeShow = highSpeedShow = 0.f;
        }

        // collisions (once the countdown is over: wrecks and the crashed car still bump) and close overtakes
        for (trafficCar &t : traffic.cars) {
            if (ph != phase::countdown && contactWith(t)) {
                t.relPrev = t.z - pz;
                continue;
            }
            double rel = t.z - pz;
            if (!t.wrecked && ph == phase::play) {
                // side clearance for near misses: across the road, from our turned footprint
                float gapX = std::fabs(t.x - px) - (t.model->W / 2 + extentX());
                // it passed us (from ahead to behind the way we are going): a near miss if close and fast
                bool passed = travel > 0 ? t.relPrev > 0.0 && rel <= 0.0 : t.relPrev < 0.0 && rel >= 0.0;
                if (passed && gapX < 1.4f && gapX > -0.05f && std::fabs(vFwd) * 3.6f >= hsKmh && mode != gameMode::freeRide) {
                    combo = comboT > 0.f ? combo + 1 : 1;
                    comboT = 3.0f;
                    int base = gapX < 0.6f ? 200 : 100;
                    if (t.dir < 0) base += 100;
                    int pts = base * combo;
                    st.score += pts;
                    st.nearMisses++;
                    st.bestCombo = std::max(st.bestCombo, combo);
                    std::string s = (gapX < 0.6f ? "CLOSE CALL +" : "NEAR MISS +") + std::to_string(pts);
                    if (combo > 1) s += "  x" + std::to_string(combo);
                    say(s, gapX < 0.6f ? rgb(255, 210, 60) : rgb(255, 255, 255), t.x < px ? -140.f : 140.f);
                    if (fx) fx->play(fx->whooshB, 90.f, 0.9f + 0.1f * std::min(combo, 5));
                }
            }
            t.relPrev = rel;
        }
        vEnd = static_cast<float>(pv->speed());
        if (ph == phase::play || st.crashes > crashesBefore) recordFrame();
        if (st.crashes > crashesBefore) dumpCrash();
    }

    void horn() {
        if (hornCool > 0.f || !fx) return;
        fx->play(fx->hornB, 80.f);
        hornCool = 0.4f;
    }
};

// ---- best scores, kept next to the game ---------------------------------------------------------
struct highScores {
    std::map<std::string, double> best;
    std::string path = "highscores.txt";
    void load() {
        std::ifstream f(path);
        std::string k;
        double v;
        while (f >> k >> v) best[k] = v;
    }
    void save() const {
        std::ofstream f(path);
        for (const auto &[k, v] : best) f << k << ' ' << static_cast<long long>(v) << '\n';
    }
    static std::string key(gameMode m, const std::string &vehicle) {
        std::string s = modeName(m);
        for (char &c : s) if (c == ' ') c = '_';
        return s + "/" + vehicle;
    }
    double get(const std::string &k) const { auto it = best.find(k); return it == best.end() ? 0.0 : it->second; }
    bool submit(const std::string &k, double v) {
        if (v <= get(k)) return false;
        best[k] = v;
        save();
        return true;
    }
};

// ---- sound settings (pause screen), kept next to the game in a git-ignored file ----------------
struct soundSettings {
    // percent, in steps of 10
    int master = 100, engine = 100, effects = 100;
    bool manualSteer = false;  // the steering setting (not a slider: the pause screen's rows after them)
    bool tractionControl = true;  // traction control
    bool stabilityControl = true; // stability control (ESC)
    std::string path = "settings.txt";
    static constexpr int COUNT = 3;
    static constexpr const char *NAMES[COUNT] = {"MASTER", "ENGINE", "EFFECTS"};
    int &at(int i) { return i == 0 ? master : i == 1 ? engine : effects; }
    void load() {
        std::ifstream f(path);
        std::string k;
        int v;
        while (f >> k >> v) {
            v = std::clamp(v, 0, 100);
            if (k == "master") master = v;
            else if (k == "engine") engine = v;
            else if (k == "effects") effects = v;
            else if (k == "manualSteer") manualSteer = v != 0;
            else if (k == "tractionControl") tractionControl = v != 0;
            else if (k == "stabilityControl") stabilityControl = v != 0;
        }
    }
    void save() const {
        std::ofstream f(path);
        f << "master " << master << "\nengine " << engine << "\neffects " << effects << "\nmanualSteer " << (manualSteer ? 1 : 0) << "\ntractionControl " << (tractionControl ? 1 : 0)
          << "\nstabilityControl " << (stabilityControl ? 1 : 0) << '\n';
    }
    void change(int i, int d) { int &v = at(i); v = std::clamp(v + d * 10, 0, 100); save(); }
};

}  // namespace tr
