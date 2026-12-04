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
    bool clutch = false;  // the clutch held in (Left Shift): manual mode only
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
        steerIn = aLat = aLong = gripUse = slide = 0.f;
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
    // The keys are on/off, so the wheel turns in at a finite rate and comes back faster. The steering
    // sets the sideways speed the driver is after (less at high speed, like a real car's steering
    // feels heavier); the tyres push toward it with a force that grows with the error, but only up to
    // what they can grip: the friction circle, mu * g, less whatever braking or accelerating uses.
    // Asking for more makes them slide (and slide friction is lower, so a slide holds on until the
    // demand drops). Turning scrubs speed through the simulation, a lot more while sliding. The body
    // rolls / leans and pitches with the accelerations and its heading follows the path on a spring.
    void handling(float dt, float steerGoal, float v) {
        const float g = 9.81f;
        bool bike = pv->isBike();
        bool live = ph == phase::play || ph == phase::countdown;

        float rate = (steerGoal * steerIn < 0.f || std::fabs(steerGoal) < std::fabs(steerIn)) ? 8.f : 4.f;
        steerIn += std::clamp(steerGoal - steerIn, -rate * dt, rate * dt);

        float muG = mu * g;
        float avail = std::sqrt(std::max(muG * muG - aLong * aLong, 0.f));
        if (sliding) avail *= 0.85f;
        avail = std::max(avail, 0.2f * muG);  // some steering is always left
        if (wheelie > 0.05f) avail *= 0.35f;  // front wheel in the air: only the rear tyre and body lean
        float cap = latCap(v);
        float want = (steerIn * cap - latV) * (bike ? 3.2f : 3.f);
        if (!live) want = -latV * 3.f;  // crashed: the car just runs out of sideways speed
        gripUse = std::fabs(want) / avail;
        if (!sliding && gripUse > 1.f && v > 8.f) sliding = true;
        else if (sliding && (gripUse < 0.9f || v < 6.f)) sliding = false;
        aLat = std::clamp(want, -avail, avail);
        latV += aLat * dt;
        px += latV * dt;
        float edge = ROAD_HALF - halfW() - 0.15f;
        if (px < -edge) { px = -edge; latV = std::max(latV, 0.f); }
        if (px > edge) { px = edge; latV = std::min(latV, 0.f); }

        // how hard the tyres work: a little near the limit, fully when sliding (the squeal, the scrub)
        float slideGoal = live && v > 8.f ? std::clamp((gripUse - 0.85f) / 0.15f, 0.f, 1.f) * 0.35f + (sliding ? 0.65f * std::min(1.f, gripUse - 0.85f) : 0.f) : 0.f;
        slide += (slideGoal - slide) * std::min(1.f, dt * 10.f);
        pv->setCorneringDrag(live ? (0.04f + 0.35f * slide) * std::fabs(aLat) : 0.0);

        // heading: the path's angle, plus the nose pushed into the turn while it slides (understeer
        // scrub), on a slightly underdamped spring so a flick overshoots and settles
        float path = std::atan2(latV, std::max(v, 6.f));
        float scrub = sliding && !bike ? (want > 0.f ? 1.f : -1.f) * std::min(gripUse - 0.9f, 1.f) * 0.12f : 0.f;
        float wY = 10.f, zY = 0.5f;
        yawRate += (wY * wY * (path + scrub - yaw) - 2.f * zY * wY * yawRate) * dt;
        yaw += yawRate * dt;

        // a bike leans into the turn as far as the acceleration needs; a car rolls out of it
        float leanGoal = bike ? std::clamp(-std::atan(aLat / g), -0.8f, 0.8f) : std::clamp(aLat * 0.009f, -0.08f, 0.08f);
        lean += (leanGoal - lean) * std::min(1.f, dt * (bike ? 8.f : 6.f));
        // nose dives under braking, squats under power, on a soft spring (a little bounce)
        float pitchGoal = std::clamp(-aLong * (bike ? 0.004f : 0.007f), -0.06f, 0.08f);
        float wP = 9.f, zP = 0.35f;
        pitchRate += (wP * wP * (pitchGoal - pitch) - 2.f * zP * wP * pitchRate) * dt;
        pitch += pitchRate * dt;

        steerVis += (steerIn * 0.35f - steerVis) * std::min(1.f, dt * 10.f);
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
            latV = -side * 3.f;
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
        double dz = v * dt;
        pz += dz;

        handling(dt, ph == phase::play ? in.steer : 0.f, v);
        if (pv->isBike()) wheelies(dt, v);
        wheelA += static_cast<float>(dz) / pmodel.wheelR;
        spin += spinV * dt;
        spinV *= std::exp(-1.2f * dt);

        // traffic
        trafficSystem::obstacle me{px, pz, halfL(), halfW(), v};
        traffic.update(dt, pz, v, me, density(), pz - 200.0);

        if (ph == phase::play) {
            st.time += dt;
            st.distance = pz - z0;
            st.topKmh = std::max(st.topKmh, pv->kmh());
            double kmh = pv->kmh();
            opposite = mode == gameMode::twoWay && px < 0.f;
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
                float gapX = std::fabs(t.x - px) - (t.model->W / 2 + halfW());
                float gapZ = static_cast<float>(std::fabs(rel)) - (t.model->L / 2 + halfL());
                if (gapX < -0.04f && gapZ < -0.02f) {
                    crash(t);
                    if (ph != phase::play) break;
                    continue;
                }
                // it passed us (from ahead to behind): a near miss if close and fast
                if (t.relPrev > 0.0 && rel <= 0.0 && gapX < 1.4f && gapX > -0.05f && pv->kmh() >= hsKmh && mode != gameMode::freeRide) {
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
        }
    }
    void save() const {
        std::ofstream f(path);
        f << "master " << master << "\nengine " << engine << "\neffects " << effects << '\n';
    }
    void change(int i, int d) { int &v = at(i); v = std::clamp(v + d * 10, 0, 100); save(); }
};

}  // namespace tr
