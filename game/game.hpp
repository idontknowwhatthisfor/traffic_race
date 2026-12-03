// the game itself: state of a run (player, traffic, score, timers) and its rules, kept apart from
// the drawing so it can run headless (--test) for checks
#pragma once
#include "world.hpp"
#include "player.hpp"
#include "sfx.hpp"
#include <map>

namespace tr {

struct controls {
    bool gas = false, brake = false;
    float steer = 0.f;  // -1 left .. +1 right
    bool clutch = false;  // the clutch held in (Left Shift): manual mode only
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
        px = laneX(2); latV = 0.f; yaw = 0.f; lean = 0.f;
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

    // the autopilot (demo, tests): takes the lane with the most room ahead, brakes in time when
    // boxed in. Room is measured to the first vehicle ahead in a lane, against how fast we close on it.
    struct laneRoom {
        float dist = 400.f, closing = 0.f;
        bool blocked = false;  // something alongside: can't move there
    };
    laneRoom roomIn(int lane, float v) const {
        laneRoom r;
        for (const trafficCar &t : traffic.cars) {
            if (std::fabs(t.x - laneX(lane)) > LANE_W * 0.5f + t.model->W / 2 + halfW() - 0.3f) continue;
            float rel = static_cast<float>(t.z - pz);
            float gap = std::fabs(rel) - t.model->L / 2 - halfL();
            if (gap < 3.f) { r.blocked = true; continue; }
            if (rel < 0.f) {
                // behind us: only a problem if it is faster and close
                if (t.dir > 0 && t.v > v && gap < 15.f) r.blocked = true;
                continue;
            }
            float closing = t.dir > 0 ? v - t.v : v + t.v;
            if (gap < r.dist) { r.dist = gap; r.closing = closing; }
        }
        return r;
    }
    static float stopDist(float closing) { return closing > 0.f ? closing * closing / (2.f * 5.5f) + closing * 0.5f + 6.f : 6.f; }
    controls autopilot() const {
        controls c;
        float v = static_cast<float>(pv->speed());
        int cur = laneOf(px);
        laneRoom here = roomIn(cur, v);
        auto score = [&](const laneRoom &r, int lane) {
            if (r.blocked) return -1e9f;
            float s = r.dist - stopDist(r.closing) * 1.5f;
            if (traffic.dirOf(lane) < 0) s -= 80.f;  // two-way: oncoming lanes only when worth it
            return s;
        };
        int target = cur;
        float best = score(here, cur);
        for (int d : {-1, 1}) {
            int l = cur + d;
            if (l < 0 || l >= LANES) continue;
            laneRoom r = roomIn(l, v);
            float sc = score(r, l);
            if (sc > best + 25.f && r.dist > stopDist(r.closing) + 5.f) { best = sc; target = l; }
        }
        // overtaking: hug the line toward a slower car alongside for a near miss
        float aim = laneX(target);
        if (target == cur && v * 3.6f > hsKmh)
            for (const trafficCar &t : traffic.cars) {
                float rel = static_cast<float>(t.z - pz);
                int tl = laneOf(t.x);
                if (t.dir > 0 && std::abs(tl - cur) == 1 && rel > 0.f && rel < 30.f && t.v < v - 3.f) {
                    aim += (t.x > px ? 1.f : -1.f) * (t.model->W > 2.2f ? 0.5f : 0.8f);
                    break;
                }
            }
        c.steer = std::clamp((aim - px) * 0.9f - latV * 0.25f, -1.f, 1.f);
        float sd = stopDist(here.closing);
        c.gas = here.dist > sd * 1.6f + 10.f;
        c.brake = here.dist < sd;
        if (pv->kmh() > 260.0 && here.dist < 200.f) c.gas = false;  // very fast cars: keep some margin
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
        float cap = (bike ? 5.5f : 4.6f) * std::clamp(v / 14.f, 0.f, 1.f) / (1.f + std::max(v - 25.f, 0.f) / 150.f);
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
