// the game itself: state of a run (player, traffic, score, timers) and its rules, kept apart from
// the drawing so it can run headless (--test) for checks
#pragma once
#include "world.hpp"
#include "player.hpp"
#include "sfx.hpp"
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
            {"steerK", &steerK}, {"gasK", &gasK}, {"nearBonus", &nearBonus}, {"hugRange", &hugRange}, {"hugGap", &hugGap}, {"oncomingMinKmh", &oncomingMinKmh}, {"maxClosing", &maxClosing},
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
    bool manualSteer = false; // steering setting (pause screen): full lock at any speed, no grip matching
    bool handbrake = false;   // held this frame (and the run is live)
    bool drifting = false;    // the tail is out: the body points off the path (handbrake, then held with the steering)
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

    // two turned rectangles on the road (centre x, z, heading, half length, half width): how far they
    // overlap, > 0 (the least push that would part them), or < 0 how far apart they are along the
    // axis that separates them most (separating axes: each box's two sides)
    struct box { float x, z, h, hl, hw; };
    static float overlap(const box &a, const box &b) {
        float dx = b.x - a.x, dz = b.z - a.z;
        float least = 1e9f;
        for (const box *o : {&a, &b})
            for (int k = 0; k < 2; k++) {
                // axis: the box's forward (k = 0) or its side (k = 1), as (x, z)
                float ax = k == 0 ? std::sin(o->h) : std::cos(o->h), az = k == 0 ? std::cos(o->h) : -std::sin(o->h);
                auto radius = [&](const box &q) {
                    float fx = std::sin(q.h), fz = std::cos(q.h);
                    return q.hl * std::fabs(fx * ax + fz * az) + q.hw * std::fabs(fz * ax - fx * az);
                };
                least = std::min(least, radius(a) + radius(b) - std::fabs(dx * ax + dz * az));
            }
        return least;
    }

    void say(const std::string &s, col c, float x = 0.f) { pops.push_back({s, 0.f, c, x}); }

    // a new run with the loaded vehicle
    void begin(std::uint32_t seed) {
        ph = phase::countdown;
        countdown = 3.f;
        lastCountBeep = 4.0;
        st = {};
        pops.clear();
        combo = 0; comboT = 0.f; crashT = 0.f; shake = 0.f; spin = spinV = 0.f;
        px = laneX(2); latV = 0.f; apTarget = -1; apChanges = apCuts = apAborts = 0; yaw = 0.f; lean = 0.f;
        steerIn = steerAng = psi = aLat = aLong = gripUse = slide = 0.f;
        keyGrip = -1.f;
        handbrake = drifting = false;
        vFwd = wallImpact = scrape = sparkDebt = 0.f;
        travel = 1;
        wallSide = 0;
        sparks.clear();
        sliding = false;
        yawRate = pitch = pitchRate = 0.f;
        wheelie = wheelieRate = wheelieRun = 0.f;
        loopedOut = false;
        clutchLaunch = stallShown = false;
        mu = tyreGrip(pv->type ? pv->type->id : "", pv->isBike()) * (env ? env->grip : 1.f);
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
        pv->sim.drive.wheelieControl = wheelieAssist;
        lastMsgTime = pv->sim.time;
        traffic.cat = cat;
        traffic.reset(mode == gameMode::twoWay, speedScale, seed);
        // traffic already on the road ahead
        for (double z = pz + 70.0; z < pz + 520.0; z += 26.0)
            for (int k = 0; k < 2; k++) traffic.spawn(std::uniform_int_distribution<int>(0, LANES - 1)(traffic.rng), z + traffic.uni(-6.f, 6.f), static_cast<float>(pv->speed()));
        for (trafficCar &c : traffic.cars) c.relPrev = c.z - pz;
        timeLeft = mode == gameMode::timeTrial ? 60.f : 0.f;
        nextCheckpoint = CHECKPOINT_M;
    }

    float density() const {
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
    float apDecel() const { return ap.brakeFrac * static_cast<float>(pv->sim.drive.P.brakeDecel); }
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
    // A bicycle model. The keys are on/off, so the wheel turns in at a finite rate and comes back
    // faster. The front wheels' angle asks for a yaw rate v tan(delta) / wheelbase, so a path
    // curving at v^2 tan(delta) / wheelbase sideways: holding the key keeps turning the car further,
    // and letting go leaves it pointing where it got to (steer back to straighten up). Full lock is
    // the vehicle's own at parking speeds; at speed the keys get less of it (as a driver's hands
    // would), enough to ask for a bit more than the tyres can grip, so holding a key at speed slides.
    // The tyres push toward the demand only up to the friction circle, mu * g, less whatever braking
    // or accelerating uses; asking for more makes them slide (and slide friction is lower, so a slide
    // holds on until the demand drops). Turning scrubs speed through the simulation, a lot more while
    // sliding. The body rolls / leans and pitches with the accelerations and its heading follows the
    // path on a spring. The car can turn all the way round (and drive back down the road). The road's
    // edge is a wall: hitting it at an angle costs the speed into it and lines the car up along it.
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
        if (sliding) avail *= 0.85f;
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
        float lock = pv->isBike() ? 0.45f : 0.6f;  // rad: ~26 / ~34 degrees at the road wheel
        if (manualSteer) return lock;  // the driver's own hands: full lock is full lock, at any speed
        float grip = keyGrip > 0.f ? keyGrip : availGrip();
        float aKeys = (sliding ? 0.8f : 0.95f) * grip;  // full keys ask for this sideways, m/s^2
        return std::min(lock, std::atan(wheelbase() * aKeys / std::max(v * v, 1.f)));
    }
    // a sideways speed, keeping the direction of travel along the road (up or down it)
    void setLatV(float lv, float v) {
        float a = std::asin(std::clamp(lv / std::max(v, 1.f), -0.99f, 0.99f));
        psi = std::cos(psi) >= 0.f ? a : PI - a;
        latV = std::max(v, 1.f) * std::sin(psi);
    }
    static inline const float RAIL_X = ROAD_HALF + 0.9f - 0.07f;  // the rails' inner face (see the renderer's rails)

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
            // and the steel's friction against the bodywork slows us (about 0.5 g while pressed on it)
            if (v > 1.f && (ph == phase::play || ph == phase::countdown)) pv->knock(std::max(0.f, 1.f - 5.f * dt / v));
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

    void handling(float dt, float steerGoal, float v, bool hbIn = false) {
        const float g = 9.81f;
        bool bike = pv->isBike();
        bool live = ph == phase::play || ph == phase::countdown;

        float rate = (steerGoal * steerIn < 0.f || std::fabs(steerGoal) < std::fabs(steerIn)) ? 8.f : 4.f;
        steerIn += std::clamp(steerGoal - steerIn, -rate * dt, rate * dt);
        float avail = availGrip();
        // the driver feels the grip change over ~0.3 s; a slide is felt at once (and eased off)
        if (keyGrip <= 0.f || sliding) keyGrip = std::min(keyGrip > 0.f ? keyGrip : avail, avail);
        keyGrip += (avail - keyGrip) * std::min(1.f, dt / 0.3f);
        steerAng = steerIn * steerLock(v);

        float want = v * v * std::tan(steerAng) / wheelbase();  // the curve the wheels ask for
        if (!live) want = -latV * 3.f;  // crashed: the car just runs out of sideways speed
        // the handbrake locks the rear wheels: they slide, so the tail comes round with the steering
        // and the body points off its path. Its tyres, sliding sideways, drag the path round toward
        // where the body points (a drift). Let go and the drift holds while the steering holds it,
        // and straightens as the front tyres pull it in (faster with opposite lock)
        handbrake = live && hbIn && v > 2.f;
        float beta = bodySlip();
        if (handbrake && v > 4.f) drifting = true;
        if (drifting && (!live || v < 3.f || (!handbrake && std::fabs(beta) < 0.06f))) drifting = false;
        if (drifting) {
            if (handbrake) avail *= 0.6f;  // the rear tyres locked: sliding friction only
            want = std::clamp(beta * v * 4.f, -avail, avail);
            gripUse = 1.3f;  // the tyres are sliding: squeal, scrub
            sliding = true;
        } else {
            gripUse = std::fabs(want) / avail;
            if (!sliding && gripUse > 1.f && v > 8.f) sliding = true;
            else if (sliding && (gripUse < 0.9f || v < 6.f)) sliding = false;
        }
        if (handbrake && v > 1.f) pv->knock(std::max(0.f, 1.f - 0.45f * mu * g * dt / v));  // the locked rears brake
        aLat = std::clamp(want, -avail, avail);
        // the path turns at aLat / v; standing still, it turns with the wheels as the car creeps
        float vt = std::max(v, 0.5f);
        psi += aLat / vt * dt;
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
            // into the rail: the speed into it goes, the car is lined up along it (up or down the road)
            wallSide = px > 0.f ? 1 : -1;
            wallImpact = std::fabs(latV);
            float along = std::cos(psi) >= 0.f ? 0.f : (psi > 0.f ? PI : -PI);
            if (live && v > 1.f) pv->knock(std::fabs(std::cos(psi)));
            yaw += along - psi;
            psi = along;
            latV = 0.f;
        }
        px = std::clamp(px, -edge, edge);

        // how hard the tyres work: a little near the limit, fully when sliding (the squeal, the scrub)
        float slideGoal = live && v > 8.f ? std::clamp((gripUse - 0.85f) / 0.15f, 0.f, 1.f) * 0.35f + (sliding ? 0.65f * std::min(1.f, gripUse - 0.85f) : 0.f) : 0.f;
        slide += (slideGoal - slide) * std::min(1.f, dt * 10.f);
        pv->setCorneringDrag(live ? (0.04f + 0.35f * slide) * std::fabs(aLat) : 0.0);

        // heading: the path's angle, plus the nose pushed into the turn while it slides (understeer
        // scrub), on a slightly underdamped spring so a flick overshoots and settles
        float path = psi;
        float scrub = sliding && !bike ? (want > 0.f ? 1.f : -1.f) * std::min(gripUse - 0.9f, 1.f) * 0.12f : 0.f;
        if (drifting) {
            // the body turns with the path, plus what the steering swings it by: with the handbrake
            // the tail comes round freely; without, the front tyres pull it back in line
            float swing = 2.4f * std::min(1.f, v / 12.f);  // rad/s of rotation at full lock
            float goal = aLat / vt + steerIn * swing - (handbrake ? 0.f : 3.f * beta);  // held at full lock it settles near 45 degrees
            yawRate += (goal - yawRate) * std::min(1.f, dt * 6.f);
            yaw += yawRate * dt;
        } else {
            float wY = 10.f, zY = 0.5f;
            yawRate += (wY * wY * (path + scrub - yaw) - 2.f * zY * wY * yawRate) * dt;
            yaw += yawRate * dt;
        }

        // a bike leans into the turn as far as the acceleration needs; a car rolls out of it
        float leanGoal = bike ? std::clamp(-std::atan(aLat / g), -0.8f, 0.8f) : std::clamp(aLat * 0.009f, -0.08f, 0.08f);
        lean += (leanGoal - lean) * std::min(1.f, dt * (bike ? 8.f : 6.f));
        // nose dives under braking, squats under power, on a soft spring (a little bounce)
        float pitchGoal = std::clamp(-aLong * (bike ? 0.004f : 0.007f), -0.06f, 0.08f);
        float wP = 9.f, zP = 0.35f;
        pitchRate += (wP * wP * (pitchGoal - pitch) - 2.f * zP * wP * pitchRate) * dt;
        pitch += pitchRate * dt;

        steerVis += (steerAng - steerVis) * std::min(1.f, dt * 10.f);
    }

    std::string crashInfo;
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
    void crash(trafficCar &t) {
        st.crashes++;
        char buf[200];
        std::snprintf(buf, sizeof buf, "hit a %s (dir %d) at dz %.1f dx %.2f, me %.0f km/h latV %.1f, it %.0f km/h, its lane %d->%d", t.model->name.c_str(), t.dir,
                      t.z - pz, t.x - px, pv->kmh(), latV, t.v * 3.6, t.lane, t.toLane);
        crashInfo = buf;
        shake = 1.f;
        if (fx) fx->play(fx->crashB);
        t.wrecked = true;
        float side = t.x >= px ? 1.f : -1.f;
        t.pushX = side * (3.f + static_cast<float>(pv->speed()) * 0.12f);
        t.spinV = side * 2.5f;
        if (mode == gameMode::freeRide) {
            // keep driving: the knock costs most of the speed
            pv->knock(0.35);
            setLatV(-side * 3.f, static_cast<float>(pv->speed()));
            say("CRASH!", rgb(255, 80, 60));
            return;
        }
        ph = phase::crashed;
        crashT = 0.f;
        spinV = -side * (2.f + static_cast<float>(pv->speed()) * 0.05f);
        overReason = "CRASHED";
    }

    void update(float dt, controls in) {
        lastIn = in;
        for (popup &p : pops) p.t += dt;
        pops.erase(std::remove_if(pops.begin(), pops.end(), [](const popup &p) { return p.t > 1.6f; }), pops.end());
        shake = std::max(0.f, shake - dt * 1.5f);
        hornCool = std::max(0.f, hornCool - dt);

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
            // wheelie control also watches the pitch (like a real one's IMU): the simulator's trims the
            // drive to the lift threshold, which in 1st can't stop a front that's already coming up
            if (pv->isBike() && pv->sim.drive.wheelieOn() && wheelie > 0.01f)
                pv->pedal *= std::clamp(1.0 - (wheelie - 0.01) * 12.0, 0.0, 1.0);
            pv->brake = in.brake;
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

        // collisions and close overtakes
        for (trafficCar &t : traffic.cars) {
            double rel = t.z - pz;
            if (!t.wrecked && ph == phase::play) {
                // the footprints as they are turned (ours by our heading, a wreck's by its spin)
                box mine{px, 0.f, heading(), halfL(), halfW()};
                box its{t.x, static_cast<float>(rel), (t.dir > 0 ? 0.f : PI) + t.spin, t.model->L / 2, t.model->W / 2};
                // side clearance for near misses: across the road, from our turned footprint
                float gapX = std::fabs(t.x - px) - (t.model->W / 2 + extentX());
                if (overlap(mine, its) > 0.03f) {
                    crash(t);
                    if (ph != phase::play) break;
                    continue;
                }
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
    bool manualSteer = false;  // the steering setting (not a slider: the pause screen's row after them)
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
        }
    }
    void save() const {
        std::ofstream f(path);
        f << "master " << master << "\nengine " << engine << "\neffects " << effects << "\nmanualSteer " << (manualSteer ? 1 : 0) << '\n';
    }
    void change(int i, int d) { int &v = at(i); v = std::clamp(v + d * 10, 0, 100); save(); }
};

}  // namespace tr
