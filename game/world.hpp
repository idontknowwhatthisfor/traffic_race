// the world: environments (suburb, desert, snow, city at night), the highway and its scenery, and
// the traffic with its simple driving (lane keeping, following, lane changes with indicators)
#pragma once
#include "models.hpp"
#include "rigid.hpp"
#include <random>

namespace tr {

// ---- environments ----------------------------------------------------------------------------
enum class sceneryStyle { suburb, desert, snow, city };

struct environment {
    const char *name;
    sceneryStyle style;
    col skyTop, skyHorizon, ground, shoulder, asphalt, line, mountain;
    float ambient, diffuse;
    vec3 sun;
    bool night;
    float fogStart, fogEnd;
    float grip;   // road surface: share of the tyres' dry grip (sand, snow, a damp night)
};

inline const std::vector<environment> &environments() {
    static const std::vector<environment> all = {
        {"Suburb", sceneryStyle::suburb, rgb(70, 130, 215), rgb(190, 215, 235), rgb(92, 150, 70), rgb(120, 115, 100), rgb(70, 72, 78), rgb(235, 235, 235), rgb(110, 140, 160), 0.45f, 0.75f, normalize(v3(-0.4f, 1.f, -0.3f)), false, 140.f, 460.f, 1.0f},
        {"Desert", sceneryStyle::desert, rgb(90, 120, 190), rgb(240, 200, 150), rgb(214, 180, 120), rgb(190, 160, 110), rgb(85, 82, 82), rgb(240, 235, 225), rgb(190, 130, 95), 0.45f, 0.8f, normalize(v3(0.7f, 0.6f, 0.4f)), false, 140.f, 470.f, 0.85f},
        {"Snow", sceneryStyle::snow, rgb(150, 165, 185), rgb(215, 222, 230), rgb(236, 240, 246), rgb(200, 205, 212), rgb(80, 84, 90), rgb(250, 250, 250), rgb(175, 185, 200), 0.6f, 0.5f, normalize(v3(-0.3f, 1.f, 0.4f)), false, 80.f, 330.f, 0.5f},
        {"City Night", sceneryStyle::city, rgb(8, 10, 24), rgb(40, 36, 60), rgb(30, 34, 36), rgb(45, 45, 50), rgb(38, 40, 46), rgb(200, 200, 190), rgb(22, 22, 36), 0.22f, 0.3f, normalize(v3(0.2f, 1.f, 0.3f)), true, 90.f, 380.f, 0.92f},
    };
    return all;
}

// ---- deterministic hashing for the scenery ------------------------------------------------------
inline std::uint32_t hash32(std::uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float hashf(std::int64_t a, int b) {  // 0..1
    return (hash32(static_cast<std::uint32_t>(a * 73856093LL) ^ hash32(static_cast<std::uint32_t>(b * 19349663 + 7))) & 0xFFFFFF) / 16777216.f;
}

// ---- road geometry --------------------------------------------------------------------------
const float LANE_W = 3.6f;
const int LANES = 4;
const float ROAD_HALF = LANE_W * LANES / 2;  // 7.2 m
inline float laneX(int lane) { return -ROAD_HALF + LANE_W * (lane + 0.5f); }
const float TRAFFIC_DRAW_DIST = 620.f;  // m: traffic further ahead than this is not drawn (the HUD's minimap reaches as far)

// ---- scenery props, built once per environment --------------------------------------------------
struct prop {
    mesh lit, glow;
};

struct scenery {
    std::vector<prop> near_, far_;  // near the road (trees, lamps) and set back (houses, buildings)
    prop lamp, rail, post;
    mesh mountains;
    const environment *env = nullptr;

    static prop tree(col leaf, float h) {
        prop p;
        p.lit.cylY(v3(0, 0, 0), 0.18f, 0.14f, h * 0.45f, rgb(100, 70, 45), 6);
        p.lit.blob(v3(0, h * 0.62f, 0), v3(h * 0.28f, h * 0.3f, h * 0.28f), leaf, 4, 7);
        p.lit.blob(v3(h * 0.12f, h * 0.8f, 0.1f), v3(h * 0.18f, h * 0.2f, h * 0.18f), shade(leaf, 1.12f), 4, 6);
        return p;
    }
    static prop pine(col needles, float h, bool snowy) {
        prop p;
        p.lit.cylY(v3(0, 0, 0), 0.16f, 0.1f, h * 0.25f, rgb(90, 60, 40), 6);
        for (int k = 0; k < 3; k++) {
            float y = h * (0.18f + 0.24f * k), r = h * (0.3f - 0.07f * k);
            p.lit.cylY(v3(0, y, 0), r, 0.f, h * 0.42f, needles, 7);
            if (snowy) p.lit.cylY(v3(0, y + h * 0.28f, 0), r * 0.33f, 0.f, h * 0.14f, rgb(245, 248, 252), 7);
        }
        return p;
    }
    static prop cactus(float h) {
        prop p;
        col g = rgb(70, 130, 70);
        p.lit.cylY(v3(0, 0, 0), 0.22f, 0.2f, h, g, 7);
        p.lit.box(v3(0.15f, h * 0.45f, -0.1f), v3(0.6f, h * 0.45f + 0.25f, 0.1f), g);
        p.lit.cylY(v3(0.5f, h * 0.45f, 0), 0.13f, 0.11f, h * 0.35f, g, 6);
        p.lit.box(v3(-0.55f, h * 0.6f, -0.08f), v3(-0.15f, h * 0.6f + 0.2f, 0.08f), g);
        p.lit.cylY(v3(-0.48f, h * 0.6f, 0), 0.12f, 0.1f, h * 0.25f, g, 6);
        return p;
    }
    static prop rock(col c, float s) {
        prop p;
        p.lit.blob(v3(0, s * 0.3f, 0), v3(s, s * 0.6f, s * 0.8f), c, 3, 6);
        return p;
    }
    static prop house(col wall, col roof, float w, float d, float h) {
        prop p;
        p.lit.box(v3(-w / 2, 0, -d / 2), v3(w / 2, h, d / 2), wall);
        // pitched roof along z
        p.lit.hexa({v3(-w / 2 - 0.4f, h, -d / 2 - 0.3f), v3(w / 2 + 0.4f, h, -d / 2 - 0.3f), v3(w / 2 + 0.4f, h, d / 2 + 0.3f), v3(-w / 2 - 0.4f, h, d / 2 + 0.3f),
                    v3(-0.05f, h + w * 0.4f, -d / 2 - 0.3f), v3(0.05f, h + w * 0.4f, -d / 2 - 0.3f), v3(0.05f, h + w * 0.4f, d / 2 + 0.3f), v3(-0.05f, h + w * 0.4f, d / 2 + 0.3f)}, roof);
        // windows and a door on both long sides
        for (float sg : {-1.f, 1.f}) {
            for (float z : {-d / 4, d / 4}) p.lit.box(v3(sg * w / 2 - 0.05f, h * 0.45f, z - 0.6f), v3(sg * w / 2 + 0.05f, h * 0.75f, z + 0.6f), GLASS);
            p.lit.box(v3(sg * w / 2 - 0.05f, 0, -0.45f), v3(sg * w / 2 + 0.05f, h * 0.6f, 0.45f), rgb(90, 60, 40));
        }
        return p;
    }
    static prop building(col wall, float w, float d, float h, bool night, std::uint32_t seed) {
        prop p;
        p.lit.box(v3(-w / 2, 0, -d / 2), v3(w / 2, h, d / 2), wall);
        p.lit.box(v3(-w / 2 + 0.5f, h, -d / 2 + 0.5f), v3(w / 2 - 0.5f, h + 0.6f, d / 2 - 0.5f), shade(wall, 0.7f));
        // a grid of windows on the face toward the road (both sides, whichever way it is placed)
        for (float sg : {-1.f, 1.f})
            for (float y = 2.5f; y < h - 1.5f; y += 3.2f)
                for (float z = -d / 2 + 1.5f; z < d / 2 - 1.f; z += 2.6f) {
                    std::uint32_t r = hash32(seed ^ static_cast<std::uint32_t>(y * 100 + z * 7 + sg * 3 + 1000));
                    bool on = night ? (r % 10) < 5 : false;
                    col c = on ? ((r >> 8) % 3 == 0 ? rgb(255, 230, 160) : rgb(255, 210, 120)) : (night ? rgb(30, 34, 44) : rgb(70, 90, 110));
                    mesh &m = on ? p.glow : p.lit;
                    m.box(v3(sg * w / 2 - 0.06f, y, z), v3(sg * w / 2 + 0.06f, y + 1.6f, z + 1.4f), c);
                }
        return p;
    }

    void build(const environment &e) {
        env = &e;
        near_.clear();
        far_.clear();
        switch (e.style) {
        case sceneryStyle::suburb:
            near_.push_back(tree(rgb(60, 130, 50), 6.f));
            near_.push_back(tree(rgb(80, 145, 55), 8.f));
            near_.push_back(tree(rgb(50, 110, 45), 7.f));
            near_.push_back(pine(rgb(40, 95, 50), 9.f, false));
            near_.push_back(rock(rgb(120, 120, 115), 0.8f));
            far_.push_back(house(rgb(230, 220, 200), rgb(150, 60, 45), 8, 10, 3.2f));
            far_.push_back(house(rgb(200, 210, 225), rgb(70, 70, 80), 9, 8, 3.f));
            far_.push_back(house(rgb(240, 235, 225), rgb(120, 80, 50), 7, 9, 3.4f));
            far_.push_back(tree(rgb(70, 135, 55), 10.f));
            break;
        case sceneryStyle::desert:
            near_.push_back(cactus(3.f));
            near_.push_back(cactus(4.2f));
            near_.push_back(rock(rgb(170, 110, 75), 1.2f));
            near_.push_back(rock(rgb(150, 100, 70), 0.7f));
            far_.push_back(rock(rgb(180, 115, 80), 6.f));
            far_.push_back(rock(rgb(160, 100, 70), 9.f));
            far_.push_back(house(rgb(220, 190, 150), rgb(160, 110, 80), 9, 8, 3.f));
            break;
        case sceneryStyle::snow:
            near_.push_back(pine(rgb(35, 80, 55), 8.f, true));
            near_.push_back(pine(rgb(30, 70, 50), 11.f, true));
            near_.push_back(pine(rgb(40, 85, 60), 6.f, true));
            near_.push_back(rock(rgb(130, 135, 145), 0.9f));
            far_.push_back(pine(rgb(30, 75, 52), 14.f, true));
            far_.push_back(house(rgb(150, 90, 60), rgb(240, 244, 250), 8, 9, 3.2f));
            break;
        case sceneryStyle::city:
            near_.push_back(tree(rgb(30, 60, 35), 6.f));
            near_.push_back(rock(rgb(60, 60, 66), 0.6f));
            for (int k = 0; k < 6; k++) {
                col wall = k % 3 == 0 ? rgb(60, 64, 76) : k % 3 == 1 ? rgb(80, 74, 70) : rgb(50, 56, 66);
                far_.push_back(building(wall, 14.f + 4.f * (k % 2), 16.f + 3.f * (k % 3), 16.f + 9.f * k, e.night, 77u * (k + 1)));
            }
            break;
        }
        // street lamp (glows at night), guard-rail section (4 m), rail post
        lamp = {};
        lamp.lit.cylY(v3(0, 0, 0), 0.09f, 0.07f, 8.f, rgb(110, 112, 118), 6);
        lamp.lit.box(v3(-1.8f, 7.85f, -0.08f), v3(0.0f, 8.0f, 0.08f), rgb(110, 112, 118));
        (e.night ? lamp.glow : lamp.lit).box(v3(-1.9f, 7.7f, -0.18f), v3(-1.3f, 7.85f, 0.18f), e.night ? rgb(255, 225, 160) : rgb(200, 200, 190));
        rail = {};
        rail.lit.box(v3(-0.04f, 0.55f, 0.f), v3(0.04f, 0.8f, 4.f), rgb(175, 178, 185));
        post = {};
        post.lit.box(v3(-0.07f, 0.f, -0.07f), v3(0.07f, 0.75f, 0.07f), rgb(120, 120, 126));
        // a ring of mountains (or a skyline) on the horizon, drawn around the camera
        mountains.clear();
        int n = 48;
        for (int k = 0; k < n; k++) {
            float a0 = 2.f * PI * k / n, a1 = 2.f * PI * (k + 1) / n, am = 0.5f * (a0 + a1);
            float R = 560.f;
            float h = e.style == sceneryStyle::city ? 40.f + 70.f * hashf(k, 3) : 30.f + 90.f * hashf(k, 1) * hashf(k, 2);
            col c = mixc(e.mountain, e.skyHorizon, 0.35f + 0.25f * hashf(k, 5));
            vec3 b0{R * std::cos(a0), -5.f, R * std::sin(a0)}, b1{R * std::cos(a1), -5.f, R * std::sin(a1)};
            if (e.style == sceneryStyle::city) {
                vec3 t0 = b0 + v3(0, h, 0), t1 = b1 + v3(0, h, 0);
                mountains.quad(b0, b1, t1, t0, c, v3(0, 0, 0));
            } else {
                vec3 peak{R * std::cos(am), h, R * std::sin(am)};
                mountains.tri(b0, b1, peak, c, v3(0, 0, 0));
                if (e.style == sceneryStyle::snow || h > 95.f) {
                    vec3 s0 = b0 + (peak - b0) * 0.75f, s1 = b1 + (peak - b1) * 0.75f;
                    mountains.tri(s0, s1, peak + v3(0, 0.5f, 0), rgb(240, 244, 250), v3(0, 0, 0));
                }
            }
        }
    }
};

// ---- traffic --------------------------------------------------------------------------------
struct trafficCar {
    int kind = 0, variant = 0;
    double z = 0.0;       // world, along the road
    float x = 0.f;        // across the road
    int lane = 0, toLane = 0;
    float v = 0.f;        // m/s along its own heading
    float want = 0.f;     // its cruising speed
    int dir = 1;          // +1 with the player, -1 oncoming
    float blink = 0.f;    // indicator time left before it moves over
    float nextChange = 8.f;
    double relPrev = 0.0; // z relative to the player last frame (near-miss detection)
    float wheelA = 0.f;
    bool brakeLights = false;
    bool wrecked = false; // knocked out of its lane by a hit: a free rigid body sliding to a stop
    float spin = 0.f, spinV = 0.f;  // its heading off its lane's, rad, and that's rate (rad/s; + turns the nose to +x)
    float vx = 0.f, vz = 0.f;       // a wreck's velocity on the road (world axes), m/s
    float pushX = 0.f;    // a car still driven: a sideways shove (m/s) from a glancing hit, dying away
    const vmodel *model = nullptr;
};

// ---- traffic as rigid boxes (game/rigid.hpp): for hits with the player and between wrecks and traffic
constexpr float HIT_E = 0.15f;      // restitution: crumpling bodywork gives back little of the bounce
constexpr float HIT_MU = 0.5f;      // body panels' friction against each other
constexpr float WRECK_HIT = 4.f;    // m/s closing: a car hit harder than this by a wreck (or the crashed player) is wrecked too
inline float trafficMass(int kind) {
    switch (static_cast<trafficKind>(kind)) {
    case trafficKind::hatch: return 1150.f;
    case trafficKind::sedan: case trafficKind::taxi: return 1500.f;
    case trafficKind::suv: return 2100.f;
    case trafficKind::pickup: return 2300.f;
    case trafficKind::van: return 2400.f;
    case trafficKind::bus: return 13000.f;
    case trafficKind::boxTruck: return 7500.f;
    case trafficKind::semi: return 18000.f;
    case trafficKind::bike: return 300.f;  // bike and rider
    default: return 1500.f;
    }
}
// a traffic vehicle as a box, z measured from z0. Free: it turns as a hit turns it (a wreck, or one
// about to be); one still driven holds its heading (its driver keeps it straight), so it only takes the push
inline rigid::body trafficBody(const trafficCar &t, double z0, bool free) {
    rigid::body b;
    b.x = t.x;
    b.z = static_cast<float>(t.z - z0);
    b.h = (t.dir > 0 ? 0.f : PI) + t.spin;
    b.vx = t.wrecked ? t.vx : t.pushX;
    b.vz = t.wrecked ? t.vz : t.dir * t.v;
    b.w = t.wrecked ? t.spinV : 0.f;
    b.m = trafficMass(t.kind);
    b.hl = t.model->L / 2;
    b.hw = t.model->W / 2;
    b.I = free ? rigid::boxInertia(b.m, b.hl, b.hw) : 1e12f;
    return b;
}
// back from the box: a wreck takes all of it; one still driven its speed along its lane and a shove
inline void takeTrafficBody(trafficCar &t, const rigid::body &b, double z0) {
    t.x = b.x;
    t.z = z0 + b.z;
    if (t.wrecked) {
        t.vx = b.vx;
        t.vz = b.vz;
        t.spinV = b.w;
        t.v = b.vz * t.dir;
    } else {
        t.v = std::max(0.f, b.vz * t.dir);
        t.pushX = std::clamp(b.vx, -4.f, 4.f);
    }
}
// knocked out of its lane: from now on a free body, sliding at the speed it had
inline void wreck(trafficCar &t) {
    if (t.wrecked) return;
    t.wrecked = true;
    t.vx = t.pushX;
    t.vz = t.dir * t.v;
    t.spinV = 0.f;
    t.pushX = 0.f;
}
// its footprint's half extents across the road and along it, as it is turned
inline float extentX(const trafficCar &t) { return t.model->W / 2 * std::fabs(std::cos(t.spin)) + t.model->L / 2 * std::fabs(std::sin(t.spin)); }
inline float extentZ(const trafficCar &t) { return t.model->W / 2 * std::fabs(std::sin(t.spin)) + t.model->L / 2 * std::fabs(std::cos(t.spin)); }

enum class gameMode { endless, twoWay, timeTrial, freeRide };
inline const char *modeName(gameMode m) {
    return m == gameMode::endless ? "Endless" : m == gameMode::twoWay ? "Two-Way" : m == gameMode::timeTrial ? "Time Trial" : "Free Ride";
}

struct trafficSystem {
    std::vector<trafficCar> cars;
    const trafficCatalogue *cat = nullptr;
    std::mt19937 rng{12345};
    bool twoWay = false;
    float speedScale = 1.f;  // traffic speeds scaled down for slow vehicles

    float uni(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
    int dirOf(int lane) const { return twoWay && lane < 2 ? -1 : 1; }

    // cruising speed for a lane (km/h): the left lanes are faster, oncoming traffic is brisk
    float laneSpeed(int lane, trafficKind k) {
        float base;
        if (dirOf(lane) < 0) base = uni(70.f, 95.f);
        else if (twoWay) base = lane == 2 ? uni(72.f, 85.f) : uni(58.f, 70.f);
        else {
            const float s[4] = {90.f, 80.f, 68.f, 58.f};
            base = s[lane] + uni(-6.f, 6.f);
        }
        if (k == trafficKind::semi || k == trafficKind::bus || k == trafficKind::boxTruck) base -= 8.f;
        return base / 3.6f * speedScale;
    }

    trafficKind pickKind(int lane) {
        float r = uni(0.f, 1.f);
        bool slowLane = dirOf(lane) > 0 && (lane == 3 || (twoWay && lane == 3));
        float heavy = slowLane ? 0.32f : 0.1f;
        if (r < heavy) {
            float h = uni(0.f, 1.f);
            return h < 0.35f ? trafficKind::semi : h < 0.7f ? trafficKind::boxTruck : trafficKind::bus;
        }
        r = uni(0.f, 1.f);
        if (r < 0.22f) return trafficKind::sedan;
        if (r < 0.42f) return trafficKind::hatch;
        if (r < 0.6f) return trafficKind::suv;
        if (r < 0.72f) return trafficKind::pickup;
        if (r < 0.82f) return trafficKind::van;
        if (r < 0.9f) return trafficKind::taxi;
        return trafficKind::bike;
    }

    void reset(bool twoWayRoad, float scale, std::uint32_t seed) {
        cars.clear();
        pileUps = 0;
        twoWay = twoWayRoad;
        speedScale = scale;
        rng.seed(seed);
    }

    bool laneFree(int lane, double z, double before, double after, const trafficCar *except = nullptr) const {
        for (const trafficCar &c : cars) {
            if (&c == except) continue;
            bool inLane = c.lane == lane || c.toLane == lane || std::fabs(c.x - laneX(lane)) < LANE_W * 0.7f;
            if (!inLane) continue;
            double half = c.model->L / 2;
            if (c.z + half > z - before && c.z - half < z + after) return false;
        }
        return true;
    }

    // room for c to move into lane: the bumper gaps to the cars there, ahead and behind, must cover
    // what the closing speed eats up while it slides across (about 2 s) plus a margin
    bool gapFor(int lane, const trafficCar &c) const {
        const float slide = LANE_W / 1.8f + 0.5f;
        for (const trafficCar &o : cars) {
            if (&o == &c) continue;
            bool inLane = o.lane == lane || o.toLane == lane || std::fabs(o.x - laneX(lane)) < LANE_W * 0.7f;
            if (!inLane) continue;
            double rel = (o.z - c.z) * c.dir;
            double gap = std::fabs(rel) - (o.model->L + c.model->L) / 2;
            float ov = o.wrecked ? 0.f : o.v * (o.dir == c.dir ? 1.f : -1.f);
            double need = rel > 0 ? 16.0 + std::max(0.f, c.v - ov) * slide : 10.0 + std::max(0.f, ov - c.v) * slide;
            if (gap < need) return false;
        }
        return true;
    }

    // one new car at z (world); false when it would block the road or crowd its lane
    bool spawn(int lane, double z, float playerV) {
        trafficKind k = pickKind(lane);
        const std::vector<vmodel> &vars = cat->kinds[static_cast<int>(k)];
        const vmodel &m = vars[std::uniform_int_distribution<int>(0, static_cast<int>(vars.size()) - 1)(rng)];
        double gap = m.L / 2 + 14.0;
        if (!laneFree(lane, z, gap, gap)) return false;
        // keep a way through: at least one lane open around this spot
        int open = 0;
        for (int l = 0; l < LANES; l++)
            if (l == lane ? false : laneFree(l, z, 22.0, 22.0)) open++;
        if (open < 1) return false;
        // two-way: the player's side must keep a lane open too, or the only way through is head-on
        if (twoWay && lane >= 2 && !laneFree(lane == 2 ? 3 : 2, z, 26.0, 26.0)) return false;
        trafficCar c;
        c.kind = static_cast<int>(k);
        c.model = &m;
        c.lane = c.toLane = lane;
        c.x = laneX(lane);
        c.z = z;
        c.dir = dirOf(lane);
        c.want = c.v = laneSpeed(lane, k);
        c.nextChange = uni(4.f, 14.f);
        (void)playerV;
        cars.push_back(c);
        return true;
    }

    // the player as an obstacle the traffic must respect: x, z, half length, half width, speed
    struct obstacle {
        float x;
        double z;
        float halfL, halfW, v;
    };

    // travel: which way the player is going along the road (-1: back down it). The window of traffic
    // kept follows it: far the way it goes, a little behind (more going backwards, where the chase
    // camera still looks up the road)
    void update(float dt, double pz, float pv, const obstacle &player, float density, double startZ = -1e18, int travel = 1) {
        double back = travel > 0 ? 120.0 : 480.0, ahead = 700.0;  // m behind and ahead, along the travel
        // despawn far behind or far ahead
        cars.erase(std::remove_if(cars.begin(), cars.end(), [&](const trafficCar &c) {
                       double rel = (c.z - pz) * travel;
                       return rel < -back || rel > ahead || (c.wrecked && rel < -40.0);
                   }), cars.end());
        // spawn to keep the density
        int target = static_cast<int>(density);
        for (int tries = 0; tries < 6 && static_cast<int>(cars.size()) < target; tries++) {
            int lane = std::uniform_int_distribution<int>(0, LANES - 1)(rng);
            int dir = dirOf(lane);
            float est = laneSpeed(lane, trafficKind::sedan);
            double z;
            if (travel < 0) z = pz - uni(430.f, 520.f);  // going back down the road: they appear ahead of us there
            else if (dir > 0 && est > pv + 4.f) z = pz - 110.0;  // faster than the player: it comes from behind
            else z = pz + uni(430.f, 520.f);
            if (z < startZ) continue;
            if (travel > 0 && dir > 0 && est > pv + 4.f && std::fabs(player.x - laneX(lane)) < LANE_W) continue;  // never spawn right behind the player
            spawn(lane, z, pv);
        }
        for (trafficCar &c : cars) {
            if (c.wrecked) {
                slideWreck(c, dt);
                continue;
            }
            // follow whatever is ahead in this lane (cars and the player)
            float lead = 1e9f, leadV = c.want;
            auto consider = [&](float ox, double oz, float ohalfL, float ov, int odir, float ohalfW, bool mine) {
                if (!mine && std::fabs(ox - c.x) > ohalfW + c.model->W / 2 + 0.3f) return;
                double ahead = (oz - c.z) * c.dir;
                if (ahead <= 0.0) return;
                float gap = static_cast<float>(ahead - ohalfL - c.model->L / 2);
                if (gap < lead) {
                    lead = gap;
                    leadV = odir == c.dir ? ov : 0.f;
                }
            };
            // (a wreck as it lies, turned across the road)
            for (const trafficCar &o : cars)
                if (&o != &c) consider(o.x, o.z, extentZ(o), o.wrecked ? 0.f : o.v, o.dir, extentX(o), o.lane == c.lane);  // incl. one merging in
            consider(player.x, player.z, player.halfL, player.v, 1, player.halfW, false);
            float safe = 8.f + c.v * 0.9f;
            float goal = c.want;
            if (lead < safe) goal = std::min(goal, leadV - (safe - lead) * 0.4f);
            goal = std::max(goal, 0.f);
            float a = std::clamp(goal - c.v, -9.f * dt, 2.5f * dt);
            c.brakeLights = a < -0.5f * dt || c.v < 1.f;
            c.v += a;
            c.z += c.dir * c.v * dt;
            c.wheelA += c.v * dt / c.model->wheelR;
            // lane changes (same-direction lanes only, never into a gap the player is in)
            c.nextChange -= dt;
            if (c.blink > 0.f) {
                c.blink -= dt;
                if (c.blink <= 0.f) {
                    if (gapFor(c.toLane, c) &&
                        !(std::fabs(player.x - laneX(c.toLane)) < LANE_W * 0.8f && std::fabs(player.z - c.z) < 16.0 + c.model->L / 2))
                        c.lane = c.toLane;
                    else c.toLane = c.lane;
                }
            } else if (c.lane == c.toLane && c.nextChange <= 0.f && c.model->L < 8.f) {
                c.nextChange = uni(6.f, 16.f);
                int d = uni(0.f, 1.f) < 0.5f ? -1 : 1;
                int nl = c.lane + d;
                if (nl >= 0 && nl < LANES && dirOf(nl) == c.dir && laneFree(nl, c.z, 12.0, 20.0, &c)) {
                    c.toLane = nl;
                    c.blink = 1.6f;
                }
            }
            float tx = laneX(c.lane);
            float dx = tx - c.x;
            float step = 1.8f * dt;
            c.x += std::clamp(dx, -step, step);
            // a shove from a glancing hit: the driver catches it within a fraction of a second
            if (c.pushX != 0.f) {
                c.x += c.pushX * dt;
                c.pushX *= std::exp(-5.f * dt);
                if (std::fabs(c.pushX) < 0.05f) c.pushX = 0.f;
            }
        }
        collide(pz);
    }

    // Wrecks (and cars shoved by a hit) against the rest of the traffic: rigid boxes, as with the
    // player. A car a wreck hits harder than WRECK_HIT is wrecked too: a pile-up. Driven cars keep
    // their gaps by themselves, so two of them are never checked
    int pileUps = 0;  // cars wrecked by other cars (for the tests)
    void collide(double z0) {
        for (std::size_t i = 0; i < cars.size(); i++)
            for (std::size_t j = i + 1; j < cars.size(); j++) {
                trafficCar &a = cars[i], &b = cars[j];
                if (!a.wrecked && !b.wrecked && a.pushX == 0.f && b.pushX == 0.f) continue;
                if (std::fabs(a.z - b.z) > (a.model->L + b.model->L) / 2 || std::fabs(a.x - b.x) > (a.model->L + b.model->L) / 2) continue;
                rigid::body A = trafficBody(a, z0, a.wrecked), B = trafficBody(b, z0, b.wrecked);
                rigid::contact k = rigid::collide(A, B);
                if (!k.hit) continue;
                if (rigid::closingSpeed(A, B, k) > WRECK_HIT) {
                    for (trafficCar *q : {&a, &b})
                        if (!q->wrecked) { wreck(*q); pileUps++; }
                    A = trafficBody(a, z0, true);
                    B = trafficBody(b, z0, true);
                }
                rigid::resolve(A, B, k, HIT_E, HIT_MU);
                takeTrafficBody(a, A, z0);
                takeTrafficBody(b, B, z0);
            }
    }

    // A wreck slides to a stop: its wheels still roll along its nose (with the brakes on, 0.6 g), the
    // tyres scrub its sideways slide off at 0.8 g, and its spin dies away. The guard rails stop it
    static constexpr float WRECK_ROLL = 6.f, WRECK_SCRUB = 8.f, WRECK_SPIN = 1.5f;
    static void slideWreck(trafficCar &c, float dt) {
        float h = (c.dir > 0 ? 0.f : PI) + c.spin;
        float fx = std::sin(h), fz = std::cos(h), sx = fz, sz = -fx;  // its nose and its side
        float u = c.vx * fx + c.vz * fz, w = c.vx * sx + c.vz * sz;
        auto toward0 = [](float q, float d) { return q > 0.f ? std::max(0.f, q - d) : std::min(0.f, q + d); };
        u = toward0(u, WRECK_ROLL * dt);
        w = toward0(w, WRECK_SCRUB * dt);
        c.vx = u * fx + w * sx;
        c.vz = u * fz + w * sz;
        c.x += c.vx * dt;
        c.z += c.vz * dt;
        c.spin += c.spinV * dt;
        c.spinV *= std::exp(-WRECK_SPIN * dt);
        // the rails' inner face (as the player's, RAIL_X in game.hpp): its turned footprint stays off it
        float edge = ROAD_HALF + 0.83f - extentX(c);
        if (std::fabs(c.x) > edge) {
            float side = c.x > 0.f ? 1.f : -1.f;
            c.x = side * edge;
            if (c.vx * side > 0.f) c.vx *= -0.2f;
            c.spinV *= 0.5f;
        }
        c.v = c.vz * c.dir;  // along its lane's way (what following traffic and the autopilot read)
        c.wheelA += u * dt / c.model->wheelR;
        c.brakeLights = true;
    }
};

}  // namespace tr
