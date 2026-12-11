// ENG RACER: an endless highway traffic game in the spirit of the mobile game Traffic Racer, driven
// by the engine simulator's engines. Every vehicle you can pick is one of the simulator's engines
// (cylinder pressures, ECU, clutch, gearbox and the vehicle mass it pushes) with its own
// synthesised sound; the game adds the highway, the traffic and the rules.
//
// It builds as one translation unit with the engine simulator, like engine_sim.cpp: the simulator's
// headers come from ENGSIM (../engine_simulator by default, see the Makefile), the game's own
// headers from game/.
#include "src/common.hpp"
#include "src/model.hpp"
#include "src/render.hpp"
#include "src/physics.hpp"
#include "src/engine_type.hpp"
#include "src/engines.hpp"
#include "engines/all.hpp"
#include "src/sound.hpp"
#include "src/wav.hpp"
#include "src/test_bike.hpp"
#include "src/test_car.hpp"
#include "src/bike_gearbox.hpp"
#include "src/turbo.hpp"
#include "src/dyno.hpp"
#include "src/drag_stats.hpp"
#include "src/dump_params.hpp"
#include "src/test_synth.hpp"

#include "game/draw.hpp"
#include <chrono>
#include <optional>

using namespace tr;

// ---------------------------------------------------------------------------------------------
// options
// ---------------------------------------------------------------------------------------------
struct gameOptions {
    std::string engsim = "../engine_simulator";
    std::string vehicle = "lfa";
    bool tuned = false;
    gameMode mode = gameMode::endless;
    int env = 0;
    bool mute = false;
    bool autopilot = false;
    bool startNow = false;      // skip the menu
    std::string screenshot;     // save a frame after `shotAt` seconds of play and quit
    float shotAt = 6.f;
    float testSeconds = 0.f;    // > 0: headless run with the autopilot, print what happened
    std::uint32_t seed = 0;
    unsigned w = 1280, h = 720;
    bool list = false;
    bool floorIt = false;       // scripted: flat out, straight ahead (to see a crash)
    int camera = 0;             // 0 chase, 1 far, 2 bumper, 3 side (C in the game)
    bool noWheelieControl = false;  // start with the bike's wheelie control off (V in the game)
    bool noTraffic = false;     // Free Ride on an empty road (the menu's TRAFFIC row)
    apConfig ap;                // the autopilot's tunables (--ap name=value,...)
};

static gameMode parseMode(const std::string &s) {
    if (s == "twoway" || s == "two-way") return gameMode::twoWay;
    if (s == "timetrial" || s == "time-trial" || s == "time") return gameMode::timeTrial;
    if (s == "free" || s == "freeride" || s == "free-ride") return gameMode::freeRide;
    if (s == "endless") return gameMode::endless;
    throw std::runtime_error("unknown mode " + s + " (endless, twoway, timetrial, free)");
}

static int parseEnv(const std::string &s) {
    std::string l = s;
    for (char &c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const char *names[] = {"suburb", "desert", "snow", "night"};
    for (int k = 0; k < 4; k++)
        if (l == names[k]) return k;
    throw std::runtime_error("unknown world " + s + " (suburb, desert, snow, night)");
}

static gameOptions parseOptions(int argc, char **argv) {
    gameOptions o;
    if (const char *e = std::getenv("ENGSIM_DIR")) o.engsim = e;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(a + " needs a value");
            return argv[++i];
        };
        if (a == "--engsim") o.engsim = next();
        else if (a == "--vehicle" || a == "--engine-type") { o.vehicle = next(); o.startNow = true; }
        else if (a == "--tuned") o.tuned = true;
        else if (a == "--mode") { o.mode = parseMode(next()); o.startNow = true; }
        else if (a == "--world") o.env = parseEnv(next());
        else if (a == "--mute") o.mute = true;
        else if (a == "--autopilot") o.autopilot = true;
        else if (a == "--play") o.startNow = true;
        else if (a == "--screenshot") o.screenshot = next();
        else if (a == "--at") o.shotAt = std::stof(next());
        else if (a == "--test") o.testSeconds = std::stof(next());
        else if (a == "--seed") o.seed = static_cast<std::uint32_t>(std::stoul(next()));
        else if (a == "--size") {
            std::string s = next();
            auto x = s.find('x');
            o.w = static_cast<unsigned>(std::stoul(s.substr(0, x)));
            o.h = static_cast<unsigned>(std::stoul(s.substr(x + 1)));
        } else if (a == "--list") o.list = true;
        else if (a == "--floor-it") o.floorIt = true;
        else if (a == "--no-wheelie-control") o.noWheelieControl = true;
        else if (a == "--no-traffic") o.noTraffic = true;
        else if (a == "--ap") {
            std::string s = next();
            for (std::size_t p = 0; p < s.size();) {
                std::size_t e = s.find(',', p);
                std::string kv = s.substr(p, e == std::string::npos ? std::string::npos : e - p);
                std::size_t q = kv.find('=');
                if (q == std::string::npos || !o.ap.set(kv.substr(0, q), std::stof(kv.substr(q + 1))))
                    throw std::runtime_error("bad --ap setting " + kv);
                p = e == std::string::npos ? s.size() : e + 1;
            }
        }
        else if (a == "--camera") {
            std::string c = next();
            o.camera = c == "chase" ? 0 : c == "far" ? 1 : c == "bumper" ? 2 : c == "side" ? 3 : -1;
            if (o.camera < 0) throw std::runtime_error("unknown camera " + c + " (chase, far, bumper, side)");
        }
        else throw std::runtime_error("unknown option " + a);
    }
    return o;
}

// the vehicles: every engine the simulator registers, in its order
static std::vector<const engineType *> vehicles() { return engineTypes(); }

static const engineType *pickType(const engineType *base, bool tuned) {
    if (!tuned) return base;
    const engineType *v = findVariant(*base, "tuned");
    return v ? v : base;
}

// ---------------------------------------------------------------------------------------------
// headless test: the autopilot drives a run, the rules are checked
// ---------------------------------------------------------------------------------------------
static int headlessTest(const gameOptions &o) {
    const engineType *base = findEngineType(o.vehicle);
    if (!base) { std::fprintf(stderr, "unknown vehicle %s\n", o.vehicle.c_str()); return 1; }
    const engineType *t = pickType(base, o.tuned);
    trafficCatalogue cat;
    cat.build();
    game g;
    g.ap = o.ap;
    g.mode = o.mode;
    g.env = &environments()[o.env];
    g.cat = &cat;
    g.pv = std::make_unique<playerVehicle>();
    std::string err;
    auto t0 = std::chrono::steady_clock::now();
    if (!g.pv->load(*t, o.engsim, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    g.pmodel = playerModelFor(base->id, t->bike);
    g.wheelieAssist = !o.noWheelieControl;
    g.noTraffic = o.noTraffic;
    g.begin(o.seed ? o.seed : 12345);
    double loadS = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("%s (%s, %s model, %s): ready at %.0f km/h in gear %d, %.0f rpm, after %.2f s of set-up\n", t->name, modeName(o.mode),
                g.pmodel.name.c_str(), t->bike ? "bike" : "car", g.pv->kmh(), g.pv->gear(), g.pv->rpm(), loadS);
    const float dt = 1.f / 60.f;
    int frames = 0, overlaps = 0, maxCars = 0;
    float wreckDepth = 0.f;  // the deepest a wreck got into another vehicle (m)
    double worst = 0.0;
    auto w0 = std::chrono::steady_clock::now();
    double nextReport = 5.0;
    float peakLat = 0.f, slideTime = 0.f;
    double preplay = 0.0;  // s of countdown, left out of the average speed
    for (float t2 = 0.f; t2 < o.testSeconds; t2 += dt, frames++) {
        controls in = o.floorIt ? controls{true, false, 0.f} : g.autopilot();
        if (g.ph == phase::countdown) preplay += dt;
        auto f0 = std::chrono::steady_clock::now();
        g.update(dt, in);
        if (g.ph == phase::play) {
            peakLat = std::max(peakLat, std::fabs(g.aLat));
            if (g.sliding) slideTime += dt;
        }
        worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - f0).count());
        maxCars = std::max(maxCars, static_cast<int>(g.traffic.cars.size()));
        // traffic must never overlap itself (lane changes and spawning keep their gaps)
        for (std::size_t a = 0; a < g.traffic.cars.size(); a++)
            for (std::size_t b = a + 1; b < g.traffic.cars.size(); b++) {
                const trafficCar &p = g.traffic.cars[a], &q = g.traffic.cars[b];
                if (p.wrecked || q.wrecked) {
                    // wrecks are boxes the collisions keep apart: how far into another vehicle one gets
                    rigid::contact k = rigid::collide(trafficBody(p, g.pz, true), trafficBody(q, g.pz, true));
                    if (k.hit) wreckDepth = std::max(wreckDepth, k.depth);
                    continue;
                }
                if (std::fabs(p.x - q.x) < (p.model->W + q.model->W) / 2 - 0.1f && std::fabs(p.z - q.z) < (p.model->L + q.model->L) / 2 - 0.1)
                    overlaps++;
            }
        if (g.st.time >= nextReport && g.ph == phase::play) {
            std::printf("  t=%5.1f s  %5.0f km/h  gear %d  %5.0f rpm  dist %6.0f m  score %7.0f  near misses %d  cars %zu%s\n", g.st.time, g.pv->kmh(),
                        g.pv->gear(), g.pv->rpm(), g.st.distance, g.st.score, g.st.nearMisses, g.traffic.cars.size(),
                        g.mode == gameMode::timeTrial ? ("  time left " + numToStr(g.timeLeft, 0)).c_str() : "");
            nextReport += 5.0;
        }
        if (g.ph == phase::over) break;
    }
    if (!g.crashInfo.empty()) std::printf("crash: %s\n", g.crashInfo.c_str());
    double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - w0).count();
    std::printf("result: %s after %.1f s: score %.0f, %.0f m, top %.0f km/h, %d near misses (best combo x%d), %d crash(es), %d scrape(s), %d checkpoint(s)\n",
                g.ph == phase::over ? g.overReason.c_str() : "still driving", g.st.time, g.st.score, g.st.distance, g.st.topKmh, g.st.nearMisses,
                g.st.bestCombo, g.st.crashes, g.st.scrapes, g.st.checkpoints);
    std::printf("perf: %d frames in %.2f s (%.1fx real time), slowest frame %.1f ms, up to %d traffic vehicles, traffic overlaps %d, %d car(s) wrecked in pile-ups (deepest into another %.2f m)\n", frames, wall,
                frames * dt / wall, worst * 1000.0, maxCars, overlaps, g.traffic.pileUps, wreckDepth);
    if (g.pv->isBike())
        std::printf("wheelies: control %s, %.1f s with the front up, highest %.0f deg (loops over past %.0f), %d loop-out(s)\n",
                    g.pv->sim.drive.wheelieControl ? "on" : "off", g.st.wheelieTime, g.st.maxWheelie * 57.2958, game::WHEELIE_LOOP * 57.2958, g.st.loopOuts);
    // the grade: average speed over the whole test after the countdown, a crash (which ends the run
    // outside Free Ride) counting as standing still for the rest of it
    double window = std::max(o.testSeconds - preplay, 1e-3);
    std::printf("average: %.1f km/h over %.0f s (%.1f km/h while driving)\n", g.st.distance / window * 3.6, window,
                g.st.time > 0 ? g.st.distance / g.st.time * 3.6 : 0.0);
    if (!o.floorIt)
        std::printf("autopilot: %d lane changes (%d across 2+ lanes), %d moves given up\n", g.apChanges, g.apCuts, g.apAborts);
    std::printf("handling: tyre grip mu %.2f (brakes %.1f m/s^2), peak lateral %.1f m/s^2 (%.2f g), sliding %.1f s\n", g.mu,
                g.pv->sim.drive.P.brakeDecel, peakLat, peakLat / 9.81, slideTime);
    double rms = g.pv->soundCount ? std::sqrt(g.pv->soundSq / g.pv->soundCount) : 0.0;
    std::printf("sound: %.0f s of engine sound synthesised, rms %.3f of full scale, peak %.3f\n", g.pv->soundCount * PHYS_DT, rms, g.pv->soundPeak);
    bool ok = rms > 0.005 && overlaps == 0 && wreckDepth < 0.5f && g.st.distance > 100.0 && worst < 1.0 / 60.0;
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

// ---------------------------------------------------------------------------------------------
// HUD helpers (SFML 2D on top of the 3D)
// ---------------------------------------------------------------------------------------------
struct hudKit {
    sf::RenderWindow *win;
    const sf::Font *font;
    sf::Vector2f size;

    void text(const std::string &s, float x, float y, unsigned px, sf::Color c, float align = 0.f, float outline = 2.f) {
        sf::Text t(*font, s, px);
        t.setFillColor(c);
        t.setOutlineColor(sf::Color(0, 0, 0, 170));
        t.setOutlineThickness(outline);
        sf::FloatRect b = t.getLocalBounds();
        t.setPosition({std::round(x - align * (b.size.x + b.position.x)), std::round(y)});
        win->draw(t);
    }
    void rect(float x, float y, float w, float h, sf::Color c, sf::Color outline = sf::Color::Transparent) {
        sf::RectangleShape r({w, h});
        r.setPosition({x, y});
        r.setFillColor(c);
        if (outline.a) { r.setOutlineColor(outline); r.setOutlineThickness(2.f); }
        win->draw(r);
    }
    // a speedometer: dial, needle, speed, gear
    void gauge(float cx, float cy, float R, double kmh, double maxKmh, const std::string &gear, const std::string &tag) {
        sf::CircleShape bg(R, 60);
        bg.setOrigin({R, R});
        bg.setPosition({cx, cy});
        bg.setFillColor(sf::Color(10, 12, 18, 190));
        bg.setOutlineColor(sf::Color(255, 255, 255, 60));
        bg.setOutlineThickness(3.f);
        win->draw(bg);
        const float a0 = 135.f * PI / 180.f, a1 = 405.f * PI / 180.f;
        // speed ticks every 20 km/h (labels every 40, or 80 on the fastest)
        int stepLbl = maxKmh > 330 ? 80 : 40;
        for (int s = 0; s <= maxKmh + 0.5; s += 20) {
            float a = a0 + (a1 - a0) * static_cast<float>(s / maxKmh);
            sf::VertexArray tick(sf::PrimitiveType::Lines);
            float r0 = s % stepLbl == 0 ? R - 30.f : R - 24.f;
            tick.append({{cx + r0 * std::cos(a), cy + r0 * std::sin(a)}, sf::Color(220, 220, 230)});
            tick.append({{cx + (R - 20.f) * std::cos(a), cy + (R - 20.f) * std::sin(a)}, sf::Color(220, 220, 230)});
            win->draw(tick);
            if (s % stepLbl == 0) {
                sf::Text t(*font, std::to_string(s), 12);
                t.setFillColor(sf::Color(200, 200, 210));
                sf::FloatRect b = t.getLocalBounds();
                t.setPosition({cx + (R - 44.f) * std::cos(a) - b.size.x / 2, cy + (R - 44.f) * std::sin(a) - 9.f});
                win->draw(t);
            }
        }
        // speed in the middle, the gear in the gap at the bottom of the dial, the needle from the hub out
        text(std::to_string(static_cast<int>(std::round(kmh))), cx, cy - 30.f, 40, sf::Color::White, 0.5f);
        text("km/h", cx, cy + 16.f, 13, sf::Color(180, 180, 190), 0.5f, 1.f);
        rect(cx - 34.f, cy + R * 0.5f, 68.f, 40.f, sf::Color(0, 0, 0, 160), sf::Color(255, 210, 80, 120));
        text(gear, cx, cy + R * 0.5f + 1.f, 26, sf::Color(255, 210, 80), 0.5f, 1.f);
        text(tag, cx, cy + R * 0.5f + 44.f, 11, sf::Color(170, 170, 180), 0.5f, 1.f);
        float an = a0 + (a1 - a0) * static_cast<float>(std::clamp(kmh / maxKmh, 0.0, 1.0));
        float c = std::cos(an), s = std::sin(an), r0 = R * 0.5f, r1 = R - 22.f;
        sf::ConvexShape needle(4);
        needle.setPoint(0, {cx + r0 * c - 4.f * s, cy + r0 * s + 4.f * c});
        needle.setPoint(1, {cx + r1 * c - 1.5f * s, cy + r1 * s + 1.5f * c});
        needle.setPoint(2, {cx + r1 * c + 1.5f * s, cy + r1 * s - 1.5f * c});
        needle.setPoint(3, {cx + r0 * c + 4.f * s, cy + r0 * s - 4.f * c});
        needle.setFillColor(sf::Color(255, 70, 50));
        win->draw(needle);
    }
};

static std::string gearLabel(const playerVehicle &p) {
    int g = p.sim.drive.gear;
    return g < 0 ? "R" : g == 0 ? "N" : std::to_string(g);
}

// a rough top speed for the dial: from the top gear at the limiter
static double dialMax(const playerVehicle &p) {
    const drivetrainParams &d = p.sim.drive.P;
    double omega = p.sim.P.revLimit * 2.0 * PI / 60.0 / (d.primary * d.ratios[d.gears]) / d.finalDrive * d.wheelRadius * 3.6;
    double top = std::min(omega, 420.0);
    return std::max(120.0, std::ceil(top / 40.0) * 40.0);
}

// the straightest clear line through the traffic from the player to `ahead` m up the road, for the
// minimap (G). The road ahead is cut into rows every STEP m and each row into columns across it; a
// cell is blocked if a car is there now, as the map shows it: the line never crosses a car on the map.
// A cell where a car will be when we get there at the speed we are doing now (each car carried on at
// its own speed: a wreck sliding, one changing lanes covering both lanes) costs extra, so the line
// goes around those too when it can, and otherwise runs on through (you will have to brake there).
// Moving across from one row to the next is limited by how fast we can steer across at this speed,
// and the path picked is the one with the least sideways movement besides. Returns the points (x
// across, z ahead), from the player out as far as a clear path reaches (all the way if one does)
static std::vector<sf::Vector2f> clearPath(const game &g, float ahead) {
    constexpr float STEP = 5.f, COL = 0.3f;
    const int rows = static_cast<int>(ahead / STEP) + 1;
    const float xLim = ROAD_HALF - g.halfW() - 0.15f;  // the centre stays this far in from the edges
    const int cols = static_cast<int>(2.f * xLim / COL) + 1;
    auto colX = [&](int c) { return -xLim + c * COL; };
    const float vp = std::max(static_cast<float>(g.pv->speed()), 8.f);  // m/s: standing still, plan as if moving off
    const float dt = STEP / vp;
    const int shift = std::max(1, static_cast<int>(g.latCap(vp) * dt / COL));  // columns we can move per row
    constexpr std::uint8_t MEET = 1, NOW = 2;  // a cell's state: we would meet a car there / a car is there now
    constexpr float MEET_COST = 6.f;           // m of steering across worth to stay out of a MEET cell
    std::vector<std::uint8_t> blocked(static_cast<size_t>(rows * cols), 0);
    if (!g.emptyRoad())
        for (const trafficCar &t : g.traffic.cars) {
            float zr = static_cast<float>(t.z - g.pz);
            float vz = t.wrecked ? t.vz : t.dir * t.v;
            if (zr + vz * (ahead / vp) < -40.f && zr < -40.f) continue;  // behind us and staying there
            float lo = t.x, hi = t.x;
            if (!t.wrecked) {  // the lane it is in and the one it is moving (or indicating) to
                lo = std::min({lo, laneX(t.lane), laneX(t.toLane)});
                hi = std::max({hi, laneX(t.lane), laneX(t.toLane)});
            }
            float reach = t.model->W / 2 + g.halfW() + 0.35f;
            // the band of z around it we must not be in: both lengths, a margin, and how far it and
            // we move against each other in one row's time
            float zReach = (t.model->L / 2 + g.halfL()) + 2.f + std::fabs(vp - vz) * dt * 0.5f;
            // and where it is now, as the map shows it (even if it will have moved on by the time we get there)
            float zNow = t.model->L / 2 + g.halfL() + STEP * 0.5f + 1.f;
            auto mark = [&](int r, float cx0, float cx1, std::uint8_t how) {
                int c0 = std::max(0, static_cast<int>(std::ceil((cx0 - reach + xLim) / COL)));
                int c1 = std::min(cols - 1, static_cast<int>(std::floor((cx1 + reach + xLim) / COL)));
                for (int c = c0; c <= c1; c++) {
                    std::uint8_t &b = blocked[static_cast<size_t>(r * cols + c)];
                    b = std::max(b, how);
                }
            };
            for (int r = 1; r < rows; r++) {
                float d = r * STEP, tt = d / vp;
                if (std::fabs(d - zr) <= zNow) mark(r, t.x, t.x, NOW);
                if (std::fabs(d - (zr + vz * tt)) <= zReach) {
                    float cx0 = lo, cx1 = hi;
                    if (t.wrecked) { float sx = t.vx * std::min(tt, 3.f); cx0 += std::min(sx, 0.f); cx1 += std::max(sx, 0.f); }
                    mark(r, cx0, cx1, MEET);
                }
            }
        }
    // least sideways movement and fewest meetings, row by row (a little extra for each move, so it holds a line when it can)
    const float INF = 1e9f;
    std::vector<float> cost(static_cast<size_t>(rows * cols), INF);
    std::vector<int> from(static_cast<size_t>(rows * cols), -1);
    int c0 = std::clamp(static_cast<int>(std::lround((std::clamp(g.px, -xLim, xLim) + xLim) / COL)), 0, cols - 1);
    cost[static_cast<size_t>(c0)] = 0.f;
    int lastRow = 0;
    for (int r = 1; r < rows; r++) {
        bool any = false;
        for (int c = 0; c < cols; c++) {
            size_t i = static_cast<size_t>(r * cols + c);
            if (blocked[i] == NOW) continue;
            float here = blocked[i] == MEET ? MEET_COST : 0.f;
            for (int p = std::max(0, c - shift); p <= std::min(cols - 1, c + shift); p++) {
                float pc = cost[static_cast<size_t>((r - 1) * cols + p)];
                if (pc >= INF) continue;
                float k = pc + here + std::abs(c - p) * COL + (c != p ? 0.05f : 0.f);
                if (k < cost[i]) { cost[i] = k; from[i] = p; }
            }
            any |= cost[i] < INF;
        }
        if (!any) break;
        lastRow = r;
    }
    // the cheapest end on the furthest row reached (nearest the middle of the road on a tie), traced back
    int best = -1;
    for (int c = 0; c < cols; c++) {
        float k = cost[static_cast<size_t>(lastRow * cols + c)];
        if (k < INF && (best < 0 || k < cost[static_cast<size_t>(lastRow * cols + best)] - 1e-4f)) best = c;
    }
    std::vector<sf::Vector2f> pts;
    for (int r = lastRow, c = best; r >= 0 && c >= 0; c = from[static_cast<size_t>(r * cols + c)], r--)
        pts.push_back({r == 0 ? g.px : colX(c), r * STEP});
    std::reverse(pts.begin(), pts.end());
    return pts;
}

// the minimap: the four lanes from a little behind the player out to where traffic stops being
// drawn, seen from above (+x on the right, as on screen). Oncoming traffic red, ours grey, wrecks dark
// time: the renderer's clock, so a car indicating blinks red in step with its indicator lights
// path: draw the clear line through the traffic (clearPath) in yellow
static void drawMinimap(hudKit &hud, const game &g, float time, float x0, float y0, float h, bool path) {
    const float BACK = 30.f, AHEAD = TRAFFIC_DRAW_DIST;
    const float laneW = 20.f, pxPerM = laneW / LANE_W, w = laneW * LANES;
    const float mPerPx = (AHEAD + BACK) / h;
    auto sy = [&](float zr) { return y0 + (AHEAD - zr) / mPerPx; };
    auto sx = [&](float x) { return x0 + (x + ROAD_HALF) * pxPerM; };
    hud.rect(x0 - 6.f, y0 - 6.f, w + 12.f, h + 12.f, sf::Color(10, 12, 18, 170));
    // lanes: the oncoming side of a two-way road tinted, dashed lines between the lanes
    for (int l = 0; l < LANES; l++)
        hud.rect(x0 + l * laneW, y0, laneW, h, g.traffic.dirOf(l) < 0 ? sf::Color(90, 40, 40, 120) : sf::Color(60, 64, 72, 140));
    for (int l = 1; l < LANES; l++) {
        bool solid = g.traffic.dirOf(l - 1) != g.traffic.dirOf(l);
        for (float y = 0.f; y < h; y += 8.f)
            if (solid || static_cast<int>(y / 8.f) % 2 == 0) hud.rect(x0 + l * laneW - 0.5f, y0 + y, 1.f, solid ? 8.f : 4.f, solid ? sf::Color(240, 200, 60, 180) : sf::Color(220, 220, 220, 110));
    }
    // a tick and label every 100 m
    for (int m = 100; m <= static_cast<int>(AHEAD); m += 100) {
        float y = sy(static_cast<float>(m));
        hud.rect(x0 - 6.f, y, 4.f, 1.f, sf::Color(200, 200, 210, 160));
        hud.text(std::to_string(m), x0 - 9.f, y - 7.f, 10, sf::Color(170, 175, 185), 1.f, 1.f);
    }
    auto mark = [&](float x, float zr, float L, float W, sf::Color c) {
        float hl = std::max(L / mPerPx, 4.f), hw = std::max(W * pxPerM, 5.f);
        float top = std::max(sy(zr + L / 2), y0), bot = std::min(top + hl, y0 + h);
        if (bot <= y0 || top >= y0 + h) return;
        hud.rect(sx(x) - hw / 2, top, hw, bot - top, c);
    };
    if (!g.emptyRoad())
        for (const trafficCar &t : g.traffic.cars) {
            float zr = static_cast<float>(t.z - g.pz);
            if (zr < -BACK - t.model->L || zr > AHEAD) continue;
            sf::Color c = t.wrecked ? sf::Color(90, 90, 95) : t.dir < 0 ? sf::Color(255, 90, 70) : sf::Color(225, 228, 235);
            // indicating or moving over: blinks red (oncoming cars blink to white, as they are red already)
            bool indicating = !t.wrecked && (t.blink > 0.f || t.toLane != t.lane);
            if (indicating && std::fmod(time, 0.7f) < 0.35f) c = t.dir < 0 ? sf::Color(255, 255, 255) : sf::Color(255, 40, 30);
            mark(t.x, zr, t.model->L, t.model->W, c);
        }
    if (path) {
        std::vector<sf::Vector2f> pts = clearPath(g, AHEAD);
        if (pts.size() >= 2) {
            // the points as a 2.5 px wide strip, smoothed a little so the column steps don't show
            for (size_t i = 1; i + 1 < pts.size(); i++) pts[i].x = 0.25f * pts[i - 1].x + 0.5f * pts[i].x + 0.25f * pts[i + 1].x;
            sf::VertexArray strip(sf::PrimitiveType::TriangleStrip);
            const sf::Color yellow(255, 225, 40, 230);
            for (size_t i = 0; i < pts.size(); i++) {
                sf::Vector2f p{sx(pts[i].x), sy(pts[i].y)};
                const sf::Vector2f &a = pts[i == 0 ? 0 : i - 1], &b = pts[i + 1 < pts.size() ? i + 1 : i];
                sf::Vector2f d{sx(b.x) - sx(a.x), sy(b.y) - sy(a.y)};
                float len = std::max(std::hypot(d.x, d.y), 1e-3f);
                sf::Vector2f n{-d.y / len * 1.25f, d.x / len * 1.25f};
                strip.append({p + n, yellow});
                strip.append({p - n, yellow});
            }
            hud.win->draw(strip);
            // the end of the line short of the top: no way through beyond it (yet)
            if (pts.back().y < AHEAD - 10.f) hud.rect(sx(pts.back().x) - 4.f, sy(pts.back().y) - 1.5f, 8.f, 3.f, yellow);
        }
    }
    mark(g.px, 0.f, g.pmodel.L, g.pmodel.W, sf::Color(255, 210, 60));
}

static sf::Color sfc(col c, int a = 255) { return sf::Color(c.r, c.g, c.b, static_cast<std::uint8_t>(a)); }

// the stars are fixed directions on the sky, projected through the camera so they stay put in the world
static void drawSky(sf::RenderWindow &w, const environment &e, sf::Vector2f size, vec3 eye, vec3 target, vec3 up, float fovDeg) {
    sf::VertexArray sky(sf::PrimitiveType::TriangleStrip, 6);
    float hy = size.y * 0.55f;
    sky[0] = {{0, 0}, sfc(e.skyTop)};
    sky[1] = {{size.x, 0}, sfc(e.skyTop)};
    sky[2] = {{0, hy}, sfc(e.skyHorizon)};
    sky[3] = {{size.x, hy}, sfc(e.skyHorizon)};
    sky[4] = {{0, size.y}, sfc(e.skyHorizon)};
    sky[5] = {{size.x, size.y}, sfc(e.skyHorizon)};
    w.draw(sky);
    if (e.night) {  // stars
        vec3 f = normalize(target - eye), r = normalize(cross(f, up)), u = cross(r, f);
        float t = std::tan(fovDeg * PI / 360.f), aspect = size.x / size.y;
        for (int k = 0; k < 140; k++) {
            float az = hashf(k, 91) * 2.f * PI, el = std::asin(0.03f + 0.97f * hashf(k, 92));
            vec3 d = v3(std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az));
            float cz = dot(f, d);
            if (cz < 0.05f) continue;
            float sx = (1.f - dot(r, d) / (cz * t * aspect)) * 0.5f * size.x;  // the view is mirrored
            float sy = (1.f - dot(u, d) / (cz * t)) * 0.5f * size.y;
            sf::RectangleShape s({1.5f, 1.5f});
            s.setPosition({sx, sy});
            s.setFillColor(sf::Color(255, 255, 255, static_cast<std::uint8_t>(80 + 150 * hashf(k, 93))));
            w.draw(s);
        }
    }
}

// ---------------------------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------------------------
int main(int argc, char **argv) {
    gameOptions opt;
    try {
        opt = parseOptions(argc, argv);
    } catch (const std::exception &ex) {
        std::fprintf(stderr, "%s\nusage: eng_game [--engsim DIR] [--vehicle ID] [--tuned] [--mode endless|twoway|timetrial|free]\n"
                             "                [--world suburb|desert|snow|night] [--mute] [--autopilot] [--size WxH]\n"
                             "                [--screenshot out.png [--at seconds]] [--test seconds [--seed n]] [--list]\n"
                             "                [--floor-it] [--no-wheelie-control] [--no-traffic] [--camera chase|far|bumper|side] [--ap name=value,...]\n", ex.what());
        return 1;
    }
    if (opt.list) {
        for (const engineType *t : vehicles())
            std::printf("%-11s %-5s %s%s\n", t->id, t->bike ? "bike" : "car", t->name, findVariant(*t, "tuned") ? "  (+ tuned)" : "");
        return 0;
    }
    if (opt.testSeconds > 0.f) return headlessTest(opt);

    std::vector<const engineType *> list = vehicles();
    int vIdx = 0;
    for (std::size_t k = 0; k < list.size(); k++)
        if (findEngineType(opt.vehicle) == list[k]) vIdx = static_cast<int>(k);
    bool tuned = opt.tuned;
    gameMode mode = opt.mode;
    int envIdx = opt.env;

    sf::Font font;
    if (!font.openFromFile(opt.engsim + "/SpaceMono-Regular.ttf") && !font.openFromFile("SpaceMono-Regular.ttf")) {
        std::fprintf(stderr, "cannot load SpaceMono-Regular.ttf from %s (set --engsim)\n", opt.engsim.c_str());
        return 1;
    }
    sf::ContextSettings ctx;
    ctx.depthBits = 24;
    ctx.antiAliasingLevel = 4;
    ctx.majorVersion = 2;
    ctx.minorVersion = 1;
    sf::RenderWindow window(sf::VideoMode({opt.w, opt.h}), "ENG RACER", sf::Style::Default, sf::State::Windowed, ctx);
    window.setFramerateLimit(60);
    window.setKeyRepeatEnabled(false);
    if (!window.setActive(true)) return 1;

    trafficCatalogue cat;
    cat.build();
    worldRenderer ren;
    ren.setEnvironment(environments()[envIdx]);
    sfx fx;
    fx.build(!opt.mute);
    highScores hs;
    hs.load();
    soundSettings snd;
    snd.load();
    int soundRow = 0;  // the pause screen's selected row: the sound sliders, then the steering
    const int PAUSE_ROWS = soundSettings::COUNT + 4;  // + steering, traction control, stability control, brake bias
    hudKit hud{&window, &font, {}};

    enum class screen { menu, loading, run, paused };
    screen scr = opt.startNow ? screen::loading : screen::menu;
    const int ROWS = 6;  // mode, vehicle, version, world, traffic, start
    int menuRow = ROWS - 1;
    bool traffic = !opt.noTraffic;  // Free Ride only: off rides an empty road
    game g;
    g.ap = opt.ap;
    g.wheelieAssist = !opt.noWheelieControl;
    // master through the listener, the engine on its stream, the effects through sfx
    auto applySound = [&] {
        sf::Listener::setGlobalVolume(static_cast<float>(snd.master));
        fx.volume = snd.effects / 100.f;
        if (g.pv && g.pv->audio) g.pv->audio->setVolume(static_cast<float>(snd.engine));
    };
    applySound();
    cameraRig cam;
    cam.mode = opt.camera;
    std::string loadError;
    bool newBest = false, submitted = false;
    bool muted = opt.mute;
    bool showPath = false;  // G: the minimap's line through the traffic (kept between runs)
    float menuT = 0.f;
    std::map<std::string, vmodel> previewCache;
    auto preview = [&](const engineType *t) -> const vmodel & {
        auto it = previewCache.find(t->id);
        if (it == previewCache.end()) it = previewCache.emplace(t->id, playerModelFor(t->id, t->bike)).first;
        return it->second;
    };
    float shotClock = 0.f;
    sf::Clock clock;
    // keys held down, tracked from window events (as the simulator does): sf::Keyboard::isKeyPressed
    // reads the hardware directly, which macOS blocks without Input Monitoring permission
    std::array<bool, sf::Keyboard::KeyCount> heldKeys{};

    while (window.isOpen()) {
        float dt = std::min(clock.restart().asSeconds(), 1.f / 20.f);
        if (!opt.screenshot.empty()) dt = 1.f / 60.f;  // scripted: fixed steps
        sf::Vector2u ws = window.getSize();
        hud.size = {static_cast<float>(ws.x), static_cast<float>(ws.y)};
        menuT += dt;

        // ---- events
        while (const std::optional ev = window.pollEvent()) {
            if (ev->is<sf::Event::Closed>()) window.close();
            if (ev->is<sf::Event::FocusLost>()) heldKeys.fill(false);
            if (const auto *r = ev->getIf<sf::Event::KeyReleased>()) {
                auto i = static_cast<unsigned>(r->code);
                if (i < sf::Keyboard::KeyCount) heldKeys[i] = false;
            }
            if (const auto *p = ev->getIf<sf::Event::KeyPressed>()) {
                auto i = static_cast<unsigned>(p->code);
                if (i < sf::Keyboard::KeyCount) heldKeys[i] = true;
            }
            if (const auto *r = ev->getIf<sf::Event::Resized>()) {
                window.setView(sf::View(sf::FloatRect({0.f, 0.f}, {static_cast<float>(r->size.x), static_cast<float>(r->size.y)})));
            }
            const auto *k = ev->getIf<sf::Event::KeyPressed>();
            if (!k) continue;
            using K = sf::Keyboard::Key;
            if (scr == screen::menu) {
                if (k->code == K::Escape) window.close();
                if (k->code == K::Up || k->code == K::W) menuRow = (menuRow + ROWS - 1) % ROWS;
                if (k->code == K::Down || k->code == K::S) menuRow = (menuRow + 1) % ROWS;
                int d = (k->code == K::Left || k->code == K::A) ? -1 : (k->code == K::Right || k->code == K::D) ? 1 : 0;
                if (d) {
                    if (menuRow == 0) mode = static_cast<gameMode>((static_cast<int>(mode) + 4 + d) % 4);
                    if (menuRow == 1) { vIdx = (vIdx + static_cast<int>(list.size()) + d) % static_cast<int>(list.size()); if (!findVariant(*list[vIdx], "tuned")) tuned = false; }
                    if (menuRow == 2 && findVariant(*list[vIdx], "tuned")) tuned = !tuned;
                    if (menuRow == 3) { envIdx = (envIdx + 4 + d) % 4; ren.setEnvironment(environments()[envIdx]); }
                    if (menuRow == 4 && mode == gameMode::freeRide) traffic = !traffic;
                }
                if (k->code == K::T && findVariant(*list[vIdx], "tuned")) tuned = !tuned;
                if (k->code == K::Enter || k->code == K::Space) scr = screen::loading;
            } else if (scr == screen::run || scr == screen::paused) {
                if (k->code == K::Escape) {
                    if (scr == screen::paused || g.ph == phase::over) { g.pv->stopAudio(); scr = screen::menu; }
                    else { scr = screen::paused; if (g.pv->audio) g.pv->audio->muted = true; }
                }
                if (k->code == K::P) {
                    scr = scr == screen::paused ? screen::run : screen::paused;
                    if (g.pv->audio) g.pv->audio->muted = scr == screen::paused || muted;
                }
                if (k->code == K::Enter && scr == screen::paused) { scr = screen::run; if (g.pv->audio) g.pv->audio->muted = muted; }
                if (scr == screen::paused) {  // sound settings
                    if (k->code == K::Up || k->code == K::W) soundRow = (soundRow + PAUSE_ROWS - 1) % PAUSE_ROWS;
                    if (k->code == K::Down || k->code == K::S) soundRow = (soundRow + 1) % PAUSE_ROWS;
                    int d = (k->code == K::Left || k->code == K::A) ? -1 : (k->code == K::Right || k->code == K::D) ? 1 : 0;
                    if (d && soundRow == soundSettings::COUNT) {  // the steering: assisted <-> manual
                        snd.manualSteer = !snd.manualSteer;
                        snd.save();
                        g.manualSteer = snd.manualSteer;
                    } else if (d && soundRow == soundSettings::COUNT + 1) {  // traction control on <-> off
                        snd.tractionControl = !snd.tractionControl;
                        snd.save();
                        g.tractionControl = snd.tractionControl;
                    } else if (d && soundRow == soundSettings::COUNT + 2) {  // stability control on <-> off
                        snd.stabilityControl = !snd.stabilityControl;
                        snd.save();
                        g.stabilityControl = snd.stabilityControl;
                    } else if (d && soundRow == soundSettings::COUNT + 3) {  // brake bias: AUTO, 10% .. 90% front
                        snd.brakeBias = std::clamp(snd.brakeBias + 10 * d, 0, 90);
                        snd.save();
                        g.brakeBias = snd.brakeBias / 100.f;
                    } else if (d) {
                        snd.change(soundRow, d);
                        applySound();
                        if (soundRow == 2) fx.play(fx.beepB, 70.f);  // a sample of the new level (the engine is silent while paused)
                    }
                }
                if (k->code == K::C) cam.mode = (cam.mode + 1) % cameraRig::MODES;
                if (k->code == K::G) showPath = !showPath;
                if (k->code == K::M) { muted = !muted; fx.on = !muted; if (g.pv->audio) g.pv->audio->muted = muted; }
                if (k->code == K::H) g.horn();
                if (k->code == K::T) g.cycleGearbox();
                if (k->code == K::Z) g.pv->sim.drive.toggleMode(g.pv->sim.time);
                if (k->code == K::V && g.pv->sim.drive.P.wheelieAccel > 0.0) {
                    g.wheelieAssist = !g.wheelieAssist;  // kept for the next runs too
                    g.pv->sim.drive.wheelieControl = g.wheelieAssist;
                    g.say(g.wheelieAssist ? "WHEELIE CONTROL ON" : "WHEELIE CONTROL OFF", rgb(200, 220, 255));
                }
                if (k->code == K::E) g.pv->sim.drive.requestShift(+1, g.pv->sim.time);
                if (k->code == K::Q) g.pv->sim.drive.requestShift(-1, g.pv->sim.time);
                if (k->code == K::R || (k->code == K::Enter && g.ph == phase::over)) scr = screen::loading;
            }
        }

        // ---- hold-to-drive controls
        controls in;
        if (window.hasFocus()) {
            using K = sf::Keyboard::Key;
            auto held = [&](K key) {
                auto i = static_cast<unsigned>(key);
                return i < sf::Keyboard::KeyCount && heldKeys[i];
            };
            in.gas = held(K::W) || held(K::Up);
            in.brake = held(K::S) || held(K::Down) || held(K::Space);
            in.steer = (held(K::D) || held(K::Right) ? 1.f : 0.f) - (held(K::A) || held(K::Left) ? 1.f : 0.f);
            in.clutch = held(K::LAlt) || held(K::RAlt);
            in.handbrake = held(K::LShift);
        }

        // ---- loading: set up a run (blocking, a second or two)
        if (scr == screen::loading) {
            window.clear(sf::Color(10, 10, 16));
            window.pushGLStates();
            hud.text("Starting the " + std::string(pickType(list[vIdx], tuned)->name) + " ...", hud.size.x / 2, hud.size.y / 2 - 20, 26, sf::Color::White, 0.5f);
            window.popGLStates();
            window.display();
            const engineType *t = pickType(list[vIdx], tuned);
            g.pv = std::make_unique<playerVehicle>();
            loadError.clear();
            if (!g.pv->load(*t, opt.engsim, loadError)) {
                std::fprintf(stderr, "%s\n", loadError.c_str());
                scr = screen::menu;
                continue;
            }
            g.mode = mode;
            g.env = &environments()[envIdx];
            g.cat = &cat;
            g.fx = &fx;
            g.pmodel = playerModelFor(list[vIdx]->id, t->bike);
            g.manualSteer = snd.manualSteer;
            g.noTraffic = !traffic;
            g.tractionControl = snd.tractionControl;
            g.stabilityControl = snd.stabilityControl;
            g.brakeBias = snd.brakeBias / 100.f;
            ren.setEnvironment(*g.env);
            g.begin(opt.seed ? opt.seed : static_cast<std::uint32_t>(std::time(nullptr)));
            g.pv->startAudio(muted || !opt.screenshot.empty());
            applySound();
            {
                int keep = cam.mode;  // the camera choice carries over to the next run
                cam = cameraRig{};
                cam.mode = keep;
            }
            cam.smoothX = g.px;
            newBest = submitted = false;
            scr = screen::run;
            clock.restart();
            continue;
        }

        // ---- update
        if (scr == screen::run) {
            controls drive = opt.floorIt ? controls{true, false, 0.f} : opt.autopilot || !opt.screenshot.empty() ? g.autopilot() : in;
            g.update(dt, drive);
            if (g.ph == phase::over && !submitted) {
                submitted = true;
                if (g.mode != gameMode::freeRide && opt.screenshot.empty()) newBest = hs.submit(highScores::key(g.mode, g.pv->type->id), g.st.score);
            }
        }

        fx.setSqueal(scr == screen::run && g.pv ? g.slide * (g.pv->isBike() ? 0.5f : 1.f) : 0.f);
        fx.setScrape(scr == screen::run && g.pv ? g.scrape : 0.f);

        // ---- draw
        window.clear(sfc(environments()[envIdx].skyHorizon));
        auto sky = [&](vec3 eye, vec3 target, vec3 up, float fov) {
            window.pushGLStates();
            drawSky(window, *ren.env, hud.size, eye, target, up, fov);
            window.popGLStates();
        };
        ren.time = menuT;
        float aspect = hud.size.x / hud.size.y;
        mat4 mirror = scaleM(v3(-1.f, 1.f, 1.f));  // +x on the right of the screen

        if (scr == screen::menu) {
            // the vehicle on the road, the camera circling it
            const vmodel &m = preview(pickType(list[vIdx], tuned));
            float a = menuT * 0.35f;
            float dist = std::max(6.5f, m.L * 1.35f + 2.f);
            vec3 eye{std::sin(a) * dist + laneX(2), 1.7f + m.H * 0.5f, std::cos(a) * dist};
            mat4 proj = mirror * perspective(50.f * PI / 180.f, aspect, 0.3f, 900.f);
            mat4 view = lookAt(eye, v3(laneX(2), m.H * 0.45f - 0.9f, 0.f), v3(0, 1, 0));
            sky(eye, v3(laneX(2), m.H * 0.45f - 0.9f, 0.f), v3(0, 1, 0), 50.f);
            ren.begin3D(proj, view, static_cast<int>(ws.x), static_cast<int>(ws.y));
            ren.drawHorizon(eye);
            ren.buildRoad(menuT * 0.0, mode == gameMode::twoWay);
            drawMesh(ren.dyn, identity());
            ren.drawScenery(10.0);
            ren.drawVehicle(m, laneX(2), 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, false, 0);
            if (ren.env->night && m.headlights) ren.headlightPool(laneX(2), m.L / 2, 0.f, 30.f);
            ren.end3D();

            window.pushGLStates();
            float cx = hud.size.x / 2;
            hud.text("ENG RACER", cx, 26, 56, sf::Color(255, 210, 60), 0.5f, 3.f);
            hud.text("highway traffic, driven by the engine simulator", cx, 92, 16, sf::Color(230, 230, 240), 0.5f);
            const engineType *t = pickType(list[vIdx], tuned);
            std::string rows[ROWS] = {std::string("MODE      < ") + modeName(mode) + " >",
                                      std::string("VEHICLE   < ") + t->name + " >  (" + (t->bike ? "bike" : "car") + ")",
                                      std::string("VERSION   < ") + (findVariant(*list[vIdx], "tuned") ? (tuned ? "Tuned" : "Stock") : "Stock only") + " >",
                                      std::string("WORLD     < ") + environments()[envIdx].name + " >",
                                      mode == gameMode::freeRide ? std::string("TRAFFIC   < ") + (traffic ? "On" : "Off") + " >" : std::string("TRAFFIC   On  (Free Ride can turn it off)"),
                                      "START"};
            float y0 = hud.size.y - 306.f;
            hud.rect(cx - 360.f, y0 - 12.f, 720.f, 276.f, sf::Color(0, 0, 0, 150));
            for (int r = 0; r < ROWS; r++) {
                bool sel = r == menuRow;
                if (sel) hud.rect(cx - 350.f, y0 + r * 36.f - 3.f, 700.f, 33.f, sf::Color(255, 210, 60, 50));
                hud.text(rows[r], cx - 330.f, y0 + r * 36.f, 21, sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235));
            }
            std::string summary = t->summary;
            if (summary.size() > 88) summary = summary.substr(0, 85) + "...";
            hud.text(summary, cx, y0 + ROWS * 36.f + 6.f, 13, sf::Color(190, 200, 215), 0.5f, 1.f);
            double best = hs.get(highScores::key(mode, t->id));
            if (best > 0 && mode != gameMode::freeRide) hud.text("BEST  " + std::to_string(static_cast<long long>(best)), cx + 330.f, y0, 18, sf::Color(120, 220, 255), 1.f);
            hud.text("Up/Down choose   Left/Right change   T tuned   Enter start   Esc quit", cx, hud.size.y - 30.f, 14, sf::Color(200, 200, 210), 0.5f, 1.f);
            if (!loadError.empty()) hud.text(loadError, cx, 120, 14, sf::Color(255, 120, 100), 0.5f, 1.f);
            window.popGLStates();
            window.display();
            if (!opt.screenshot.empty() && menuT > opt.shotAt) {  // a shot of the menu
                sf::Texture tex(window.getSize());
                tex.update(window);
                return tex.copyToImage().saveToFile(opt.screenshot) ? 0 : 1;
            }
            continue;
        }

        // the run
        cam.follow(g, dt);
        mat4 proj = mirror * perspective(cam.fov * PI / 180.f, aspect, 0.3f, 900.f);
        mat4 view = lookAt(cam.eye, cam.target, cam.up);
        sky(cam.eye, cam.target, cam.up, cam.fov);
        ren.drawGame(g, proj, view, cam.eye, static_cast<int>(ws.x), static_cast<int>(ws.y), cam.mode == 3);

        window.pushGLStates();
        {
            const float W = hud.size.x, H = hud.size.y;
            // speed lines at the edges at high speed
            float sp = static_cast<float>(std::clamp((g.pv->kmh() - 140.0) / 160.0, 0.0, 1.0));
            if (sp > 0.f && g.ph == phase::play) {
                sf::VertexArray lines(sf::PrimitiveType::Lines);
                for (int k = 0; k < 26; k++) {
                    float u = hashf(k + static_cast<int>(g.pz / 7.0) * 31, 5), side = k % 2 ? 1.f : -1.f;
                    float x = W / 2 + side * (W * 0.35f + u * W * 0.15f), y = H * (0.15f + 0.7f * hashf(k, static_cast<int>(g.pz / 5.0)));
                    float dx = (x - W / 2) * 0.12f * sp, dy = (y - H * 0.45f) * 0.12f * sp;
                    sf::Color c(255, 255, 255, static_cast<std::uint8_t>(90 * sp));
                    lines.append({{x, y}, c});
                    lines.append({{x + dx, y + dy}, sf::Color(255, 255, 255, 0)});
                }
                window.draw(lines);
            }
            // score / distance / mode
            hud.rect(14, 12, 300, 96, sf::Color(0, 0, 0, 120));
            if (g.mode == gameMode::timeTrial) {
                hud.text("DIST  " + numToStr(static_cast<float>(g.st.distance / 1000.0), 2) + " km", 26, 18, 26, sf::Color::White);
                hud.text("next checkpoint " + numToStr(static_cast<float>((g.nextCheckpoint - g.st.distance) / 1000.0), 2) + " km", 26, 54, 14, sf::Color(190, 200, 215), 0.f, 1.f);
            } else if (g.mode == gameMode::freeRide) {
                hud.text("FREE RIDE", 26, 18, 26, sf::Color::White);
                hud.text(numToStr(static_cast<float>(g.st.distance / 1000.0), 2) + " km   crashes " + std::to_string(g.st.crashes), 26, 54, 14, sf::Color(190, 200, 215), 0.f, 1.f);
            } else {
                hud.text("SCORE  " + std::to_string(static_cast<long long>(g.st.score)), 26, 18, 26, sf::Color::White);
                hud.text(numToStr(static_cast<float>(g.st.distance / 1000.0), 2) + " km   near misses " + std::to_string(g.st.nearMisses), 26, 54, 14, sf::Color(190, 200, 215), 0.f, 1.f);
            }
            double best = hs.get(highScores::key(g.mode, g.pv->type->id));
            if (g.mode != gameMode::freeRide) hud.text("BEST " + std::to_string(static_cast<long long>(best)), 26, 78, 13, sf::Color(120, 220, 255), 0.f, 1.f);
            if (g.mode == gameMode::timeTrial) {
                sf::Color c = g.timeLeft < 10.f && std::fmod(menuT, 0.5f) < 0.25f ? sf::Color(255, 80, 60) : sf::Color::White;
                hud.text(std::to_string(static_cast<int>(std::ceil(g.timeLeft))), W / 2, 64, 52, c, 0.5f, 3.f);
                hud.text("TIME", W / 2, 122, 14, sf::Color(220, 220, 230), 0.5f, 1.f);
            }
            // bonuses
            float by = 120.f;
            if (g.highSpeedShow > 0.f && g.mode != gameMode::freeRide && g.mode != gameMode::timeTrial) { hud.text("HIGH SPEED  x1.5", 26, by, 15, sf::Color(255, 210, 60)); by += 24; }
            if (g.oppositeShow > 0.f) { hud.text("OPPOSITE LANE  x2", 26, by, 15, sf::Color(255, 120, 80)); by += 24; }
            if (g.combo > 1) hud.text("COMBO x" + std::to_string(g.combo), 26, by, 15, sf::Color(120, 255, 160));
            // popups float up from the middle
            for (const popup &p : g.pops) {
                float a = std::clamp(1.6f - p.t, 0.f, 1.f);
                hud.text(p.text, W / 2 + p.x, H * 0.33f - p.t * 50.f, 26, sfc(p.c, static_cast<int>(255 * a)), 0.5f, 2.f);
            }
            // the minimap, on the left between the bonuses (under the score) and the pedal bars
            {
                const float top = 200.f, bottom = H - 150.f;
                float mh = std::min(420.f, bottom - top);
                if (mh > 80.f) drawMinimap(hud, g, ren.time, 46.f, top, mh, showPath);
            }
            // gauge
            const playerVehicle &p = *g.pv;
            std::string tag = g.gearboxTag();
            if (p.sim.drive.P.wheelieAccel > 0.0 && !p.sim.drive.wheelieControl) tag += "  WC OFF";
            if (!p.sim.drive.boxWorksClutch() && p.sim.drive.clutchPedal) tag += "  CLUTCH";
            if (p.sim.stalled) tag += "  STALL";
            hud.gauge(W - 150.f, H - 160.f, 128.f, p.kmh(), dialMax(p), gearLabel(p), tag);
            // the rev counter, top middle: 0 to the rev limit, segments lit up to the rpm, the red zone the
            // segments from 500 rpm under the limit. The lit segments blink red once the red zone lights
            // up, and blue from peak power until then
            {
                const int SEG = 50;
                const double limit = p.sim.P.revLimit, rpm = p.rpm(), peak = p.peakPowerRpm();
                const int redSeg = static_cast<int>(std::ceil((limit - 500.0) / limit * SEG));  // the first red segment
                const double redFrom = limit * redSeg / SEG;
                const float bw = 420.f, bx = W / 2 - bw / 2, by = 18.f;
                const bool blinkOn = std::fmod(ren.time, 0.16f) < 0.08f;
                const bool redBlink = rpm > redFrom;
                const bool blueBlink = !redBlink && peak > 0.0 && rpm >= peak;
                sf::Color frame = sf::Color(10, 12, 18, 190);
                if (blinkOn && redBlink) frame = sf::Color(120, 20, 15, 220);
                else if (blinkOn && blueBlink) frame = sf::Color(15, 50, 120, 220);
                hud.rect(bx - 8.f, by - 7.f, bw + 16.f, 30.f, frame);
                const float segW = bw / SEG;
                for (int k = 0; k < SEG; k++) {
                    double r0 = limit * k / SEG;
                    sf::Color c = k >= redSeg ? sf::Color(255, 60, 50) : sf::Color(235, 235, 230);
                    bool lit = rpm > r0;
                    if (lit && blinkOn && redBlink) c = sf::Color(255, 40, 30);
                    else if (lit && blinkOn && blueBlink) c = sf::Color(60, 150, 255);
                    if (!lit) c.a = 46;
                    hud.rect(bx + k * segW + 1.f, by, segW - 2.f, 16.f, c);
                }
                sf::Color txt = redBlink ? sf::Color(255, 60, 50) : blueBlink ? sf::Color(90, 170, 255) : sf::Color(200, 200, 210);
                hud.text(std::to_string(static_cast<int>(rpm)) + " rpm", W / 2, by + 26.f, 13, txt, 0.5f, 1.f);
            }
            // the controls as the simulation sees them, like the simulator's bars: the throttle it is
            // actually at, the brakes, and the clutch as pedal / lever travel (1 - engagement), which
            // also shows the automatic, the DCT and the bikes' auto clutch at work
            {
                const float bx = 76.f, bw = 200.f, bh = 9.f;
                auto bar = [&](float y, const char *label, float frac, sf::Color fill) {
                    hud.text(label, 16.f, y - 4.f, 12, sf::Color(200, 204, 214), 0.f, 1.f);
                    hud.rect(bx, y, bw, bh, sf::Color(40, 44, 56, 220));
                    hud.rect(bx, y, bw * std::clamp(frac, 0.f, 1.f), bh, fill);
                };
                const auto &d = p.sim.drive;
                // the brake bias: the front's share (setting, or AUTO's split as the loads are now)
                if (!p.isBike()) {
                    float y = H - 128.f, f = std::clamp(g.brakeFrontNow, 0.f, 1.f);
                    hud.text("BIAS", 16.f, y - 4.f, 12, sf::Color(200, 204, 214), 0.f, 1.f);
                    hud.rect(bx, y, bw, bh, sf::Color(40, 44, 56, 220));
                    hud.rect(bx, y, bw * f, bh, sf::Color(235, 70, 70));
                    hud.rect(bx + bw * 0.5f - 1.f, y - 2.f, 2.f, bh + 4.f, sf::Color(230, 230, 240, 160));  // 50:50
                    std::string t = std::to_string(static_cast<int>(std::lround(f * 100.f))) + "% F" + (g.brakeBias > 0.f ? "" : "  AUTO");
                    hud.text(t, bx + bw + 12.f, y - 4.f, 12, sf::Color(200, 204, 214), 0.f, 1.f);
                }
                bar(H - 112.f, "GAS", static_cast<float>(p.sim.pedal), sf::Color(245, 150, 60));
                bar(H - 96.f, "BRAKE", d.brake ? 1.f : 0.f, sf::Color(235, 70, 70));
                bar(H - 80.f, "CLUTCH", static_cast<float>(1.0 - d.clutch), sf::Color(80, 140, 240));
                // traction control's light: lit while it cuts the power or holds the tail; "TC OFF" when off
                // (a car's: a bike's arcade handling has no aids to show)
                if (p.isBike()) {}
                else if (!g.tractionControl) hud.text("TC OFF", bx + bw + 12.f, H - 100.f, 13, sf::Color(255, 150, 60), 0.f, 1.f);
                else if (g.tcActive) hud.text("TC", bx + bw + 12.f, H - 100.f, 15, sf::Color(255, 210, 60), 0.f, 1.f);
                // stability control's light, beside it: lit while it brakes a wheel; "ESC OFF" when off
                if (p.isBike()) {}
                else if (!g.stabilityControl) hud.text("ESC OFF", bx + bw + 80.f, H - 100.f, 13, sf::Color(255, 150, 60), 0.f, 1.f);
                else if (g.escActive) hud.text("ESC", bx + bw + 80.f, H - 100.f, 15, sf::Color(255, 210, 60), 0.f, 1.f);
            }
            // the engine
            hud.text(std::string(p.type->name) + (p.type->hudTag && *p.type->hudTag ? std::string("  ") + p.type->hudTag : ""), 16, H - 46.f, 15, sf::Color(230, 230, 240), 0.f, 1.f);
            hud.text("W/S gas/brake  A/D steer  LShift handbrake  Alt clutch  H horn  C camera  T gearbox  E/Q shift  V wheelie  M mute  P pause", 16, H - 24.f, 12, sf::Color(170, 175, 185), 0.f, 1.f);
            // countdown
            if (g.ph == phase::countdown) {
                int n = static_cast<int>(std::ceil(g.countdown));
                hud.text(n > 0 ? std::to_string(n) : "GO!", W / 2, H * 0.3f, 96, sf::Color(255, 210, 60), 0.5f, 4.f);
            } else if (g.ph == phase::play && g.st.time < 1.f) {
                hud.text("GO!", W / 2, H * 0.3f, 96, sf::Color(255, 210, 60, static_cast<std::uint8_t>(255 * (1.f - g.st.time))), 0.5f, 4.f);
            }
            if (g.shake > 0.6f) hud.rect(0, 0, W, H, sf::Color(255, 255, 255, static_cast<std::uint8_t>(120 * (g.shake - 0.6f) / 0.4f)));
            if (g.ph == phase::crashed) hud.text(g.overReason, W / 2, H * 0.28f, 72, sf::Color(255, 70, 50), 0.5f, 4.f);
            if (g.ph == phase::over) {
                hud.rect(W / 2 - 280.f, H / 2 - 180.f, 560.f, 340.f, sf::Color(0, 0, 0, 190), sf::Color(255, 210, 60));
                hud.text(g.overReason, W / 2, H / 2 - 165.f, 44, sf::Color(255, 90, 60), 0.5f);
                std::string lines[] = {
                    g.mode == gameMode::timeTrial ? "DISTANCE  " + numToStr(static_cast<float>(g.st.distance / 1000.0), 2) + " km" : "SCORE     " + std::to_string(static_cast<long long>(g.st.score)),
                    "distance  " + numToStr(static_cast<float>(g.st.distance / 1000.0), 2) + " km in " + numToStr(static_cast<float>(g.st.time), 0) + " s",
                    "top speed " + std::to_string(static_cast<int>(g.st.topKmh)) + " km/h",
                    "near misses " + std::to_string(g.st.nearMisses) + "   best combo x" + std::to_string(g.st.bestCombo),
                    g.mode == gameMode::twoWay ? "opposite lane " + numToStr(static_cast<float>(g.st.oppositeTime), 1) + " s" : g.mode == gameMode::timeTrial ? "checkpoints " + std::to_string(g.st.checkpoints) : ""};
                float y = H / 2 - 95.f;
                for (const std::string &l : lines) {
                    if (l.empty()) continue;
                    hud.text(l, W / 2 - 230.f, y, 20, sf::Color::White, 0.f, 1.f);
                    y += 34.f;
                }
                if (newBest) hud.text("NEW BEST!", W / 2 + 230.f, H / 2 - 95.f, 20, sf::Color(120, 220, 255), 1.f);
                hud.text("Enter / R  race again      Esc  menu", W / 2, H / 2 + 122.f, 16, sf::Color(255, 220, 90), 0.5f, 1.f);
            }
            if (scr == screen::paused) {
                hud.rect(0, 0, W, H, sf::Color(0, 0, 0, 120));
                hud.text("PAUSED", W / 2, H / 2 - 150.f, 60, sf::Color::White, 0.5f, 3.f);
                hud.text("P / Enter resume     R restart     Esc menu", W / 2, H / 2 - 70.f, 18, sf::Color(220, 220, 230), 0.5f, 1.f);
                // sound settings
                const float bx = W / 2 - 220.f, y0 = H / 2 + 10.f;
                hud.rect(bx - 20.f, y0 - 40.f, 480.f, 40.f + PAUSE_ROWS * 40.f + 100.f, sf::Color(0, 0, 0, 150));
                hud.text("SOUND", W / 2, y0 - 32.f, 18, sf::Color(255, 210, 60), 0.5f, 1.f);
                for (int r = 0; r < soundSettings::COUNT; r++) {
                    bool sel = r == soundRow;
                    float y = y0 + r * 40.f;
                    int v = snd.at(r);
                    if (sel) hud.rect(bx - 10.f, y - 4.f, 460.f, 34.f, sf::Color(255, 210, 60, 50));
                    sf::Color c = sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235);
                    hud.text(soundSettings::NAMES[r], bx, y, 18, c);
                    hud.rect(bx + 120.f, y + 8.f, 220.f, 10.f, sf::Color(40, 44, 56, 220));
                    hud.rect(bx + 120.f, y + 8.f, 2.2f * v, 10.f, sel ? sf::Color(255, 210, 60) : sf::Color(160, 170, 190));
                    hud.text(std::to_string(v) + "%", bx + 440.f, y, 18, c, 1.f);
                }
                {  // the steering setting
                    int r = soundSettings::COUNT;
                    bool sel = r == soundRow;
                    float y = y0 + r * 40.f + 10.f;
                    if (sel) hud.rect(bx - 10.f, y - 4.f, 460.f, 34.f, sf::Color(255, 210, 60, 50));
                    sf::Color c = sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235);
                    hud.text("STEERING", bx, y, 18, c);
                    hud.text(snd.manualSteer ? "< MANUAL >" : "< ASSISTED >", bx + 440.f, y, 18, c, 1.f);
                }
                {  // traction control
                    int r = soundSettings::COUNT + 1;
                    bool sel = r == soundRow;
                    float y = y0 + r * 40.f + 10.f;
                    if (sel) hud.rect(bx - 10.f, y - 4.f, 460.f, 34.f, sf::Color(255, 210, 60, 50));
                    sf::Color c = sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235);
                    hud.text("TRACTION CTRL", bx, y, 18, c);
                    hud.text(snd.tractionControl ? "< ON >" : "< OFF >", bx + 440.f, y, 18, c, 1.f);
                }
                {  // stability control
                    int r = soundSettings::COUNT + 2;
                    bool sel = r == soundRow;
                    float y = y0 + r * 40.f + 10.f;
                    if (sel) hud.rect(bx - 10.f, y - 4.f, 460.f, 34.f, sf::Color(255, 210, 60, 50));
                    sf::Color c = sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235);
                    hud.text("STABILITY CTRL", bx, y, 18, c);
                    hud.text(snd.stabilityControl ? "< ON >" : "< OFF >", bx + 440.f, y, 18, c, 1.f);
                }
                {  // brake bias
                    int r = soundSettings::COUNT + 3;
                    bool sel = r == soundRow;
                    float y = y0 + r * 40.f + 10.f;
                    if (sel) hud.rect(bx - 10.f, y - 4.f, 460.f, 34.f, sf::Color(255, 210, 60, 50));
                    sf::Color c = sel ? sf::Color(255, 220, 90) : sf::Color(225, 225, 235);
                    hud.text("BRAKE BIAS", bx, y, 18, c);
                    std::string val = snd.brakeBias > 0 ? std::to_string(snd.brakeBias) + "% FRONT" : "AUTO";
                    hud.text("< " + val + " >", bx + 440.f, y, 18, c, 1.f);
                }
                {  // what the selected driving setting does
                    const char *help = soundRow == soundSettings::COUNT
                                           ? (snd.manualSteer ? "manual: full lock at any speed, steer with care" : "assisted: full lock turns as hard as the grip allows")
                                       : soundRow == soundSettings::COUNT + 1
                                           ? (snd.tractionControl ? "on: cuts the power before the wheels spin or the tail steps out"
                                                                  : "off: too much power spins the wheels and steps the tail out")
                                       : soundRow == soundSettings::COUNT + 2
                                           ? (snd.stabilityControl ? "on: brakes single wheels to hold the tail in line, braking or lifting"
                                                                  : "off: braking or a lift mid-turn can step the tail out")
                                       : soundRow == soundSettings::COUNT + 3
                                           ? (snd.brakeBias > 0 ? "front's share of the braking: more pushes wide, less steps the tail out"
                                                                : "auto: split by the load on each axle, so neither locks first")
                                           : "";
                    hud.text(help, W / 2, y0 + PAUSE_ROWS * 40.f + 14.f, 13, sf::Color(190, 195, 205), 0.5f, 1.f);
                }
                hud.text("Up/Down choose   Left/Right change", W / 2, y0 + PAUSE_ROWS * 40.f + 40.f, 14, sf::Color(200, 200, 210), 0.5f, 1.f);
            }
        }
        window.popGLStates();
        window.display();

        if (!opt.screenshot.empty() && scr == screen::run) {
            shotClock += dt;
            if (shotClock >= opt.shotAt + 3.f) {  // + the countdown
                sf::Texture tex(window.getSize());
                tex.update(window);
                if (!tex.copyToImage().saveToFile(opt.screenshot)) return 1;
                if (std::getenv("DUMP_TRAFFIC"))
                    for (const trafficCar &t : g.traffic.cars)
                        if (std::fabs(t.z - g.pz) < 40.0) std::printf("  %s dir %d x %.1f rel %.1f\n", t.model->name.c_str(), t.dir, t.x, t.z - g.pz);
                std::printf("saved %s at %.1f s: %.0f km/h, score %.0f, %zu traffic vehicles, lateral %.1f m/s^2, x %.2f m%s, wheelie %.0f deg\n", opt.screenshot.c_str(), g.st.time, g.pv->kmh(), g.st.score,
                            g.traffic.cars.size(), g.aLat, g.px, g.sliding ? ", sliding" : "", g.wheelie * 57.2958f);
                return 0;
            }
        }
    }
    return 0;
}
