// simple low-poly 3D models of the vehicles: cars (hatchback, sedan, coupe, supercar, hypercar,
// SUV, pickup, van, an open-wheeler), trucks (box truck, semi, bus) and bikes (sport bike, cruiser,
// underbone), each with a rider where it has one. Built from boxes, slanted boxes, cylinders and
// blobs at start-up; nothing is loaded from disk.
#pragma once
#include "gfx.hpp"

namespace tr {

struct vmodel {
    std::string name;
    mesh body;               // lit
    mesh glow;               // unlit: head and tail lights
    mesh wheel;              // one wheel at the origin, axle along x
    std::vector<vec3> wheels;
    float wheelR = 0.32f;
    float L = 4.f, W = 1.8f, H = 1.5f;  // collision box (and shadow)
    bool bike = false;
    bool headlights = true;  // lights the road at night (the F1 car has none)
    vec3 headL{0, 0, 0}, headR{0, 0, 0};  // headlight positions (for the night glow)
    vec3 tailL{0, 0, 0}, tailR{0, 0, 0};
};

const col GLASS = rgb(40, 52, 66), TYRE = rgb(28, 28, 30), DARK = rgb(45, 45, 50), CHROME = rgb(190, 192, 198);
const col HEAD = rgb(255, 246, 214), TAIL = rgb(230, 30, 30), AMBER = rgb(255, 160, 20);

inline mesh makeWheel(float r, float w, col rim = rgb(170, 172, 178), int seg = 12) {
    mesh m;
    m.cylX({0, 0, 0}, r, w, TYRE, seg, TYRE);
    // the rim: a smaller disc proud of each side, and spokes as a cross so the turning shows
    m.cylX({0, 0, 0}, r * 0.62f, w + 0.02f, rim, seg, rim);
    m.box(v3(-w / 2 - 0.02f, -0.035f, -r * 0.58f), v3(w / 2 + 0.02f, 0.035f, r * 0.58f), shade(rim, 0.6f));
    m.box(v3(-w / 2 - 0.02f, -r * 0.58f, -0.035f), v3(w / 2 + 0.02f, r * 0.58f, 0.035f), shade(rim, 0.6f));
    return m;
}

// ---- cars -----------------------------------------------------------------------------------
struct carShape {
    float L = 4.4f, W = 1.8f;
    float clear = 0.18f, belt = 0.95f, roof = 1.45f;
    float noseY = 0.72f, tailY = 0.9f;
    float ws = 0.75f;          // windscreen base, metres back from the nose
    float roofFront = 1.6f;    // roof's front edge, back from the nose
    float roofBack = 3.3f;     // roof's rear edge, back from the nose
    float rearBase = 3.9f;     // rear glass meets the body, back from the nose
    float wheelR = 0.31f, wheelW = 0.22f, wheelbase = 2.6f;
    col paint = rgb(200, 30, 30);
    col rim = rgb(170, 172, 178);
    bool spoiler = false, sideIntakes = false, roofBar = false, bed = false;
    col roofSign{0, 0, 0, 0};  // a taxi sign
};

inline vmodel buildCar(const carShape &s, const std::string &name) {
    vmodel m;
    m.name = name;
    m.L = s.L; m.W = s.W; m.H = s.roof;
    const float hw = s.W / 2, zf = s.L / 2, zr = -s.L / 2;
    const float zws = zf - s.ws, zrf = zf - s.roofFront, zrb = zf - s.roofBack, zrear = zf - s.rearBase;
    col p = s.paint;
    // lower body, front part (nose to windscreen) and rear part (windscreen to tail)
    m.body.hexa({v3(-hw, s.clear, zws), v3(hw, s.clear, zws), v3(hw - 0.05f, s.clear + 0.05f, zf), v3(-hw + 0.05f, s.clear + 0.05f, zf),
                 v3(-hw, s.belt, zws), v3(hw, s.belt, zws), v3(hw - 0.12f, s.noseY, zf - 0.12f), v3(-hw + 0.12f, s.noseY, zf - 0.12f)}, p, 1.1f);
    m.body.hexa({v3(-hw + 0.05f, s.clear + 0.05f, zr), v3(hw - 0.05f, s.clear + 0.05f, zr), v3(hw, s.clear, zws), v3(-hw, s.clear, zws),
                 v3(-hw + 0.1f, s.tailY, zr + 0.06f), v3(hw - 0.1f, s.tailY, zr + 0.06f), v3(hw, s.belt, zws), v3(-hw, s.belt, zws)}, p, 1.1f);
    if (s.roof > s.belt + 0.05f) {
        // glass house, roof and the pillars between the windows
        float gb = hw - 0.07f, gt = hw - 0.24f;
        float zbB = std::max(zrear, zr + 0.08f);
        m.body.hexa({v3(-gb, s.belt, zbB), v3(gb, s.belt, zbB), v3(gb, s.belt, zws), v3(-gb, s.belt, zws),
                     v3(-gt, s.roof, zrb), v3(gt, s.roof, zrb), v3(gt, s.roof, zrf), v3(-gt, s.roof, zrf)}, GLASS);
        m.body.hexa({v3(-gt - 0.01f, s.roof - 0.02f, zrb - 0.02f), v3(gt + 0.01f, s.roof - 0.02f, zrb - 0.02f),
                     v3(gt + 0.01f, s.roof - 0.02f, zrf + 0.02f), v3(-gt - 0.01f, s.roof - 0.02f, zrf + 0.02f),
                     v3(-gt + 0.02f, s.roof + 0.04f, zrb + 0.03f), v3(gt - 0.02f, s.roof + 0.04f, zrb + 0.03f),
                     v3(gt - 0.02f, s.roof + 0.04f, zrf - 0.03f), v3(-gt + 0.02f, s.roof + 0.04f, zrf - 0.03f)}, p);
        // B pillar
        float zb = 0.5f * (zrf + zrb) + 0.1f;
        for (float sg : {-1.f, 1.f}) {
            float xb = sg * (gb + 0.012f), xt = sg * (gt + 0.012f);
            m.body.hexa({v3(xb - 0.02f, s.belt, zb - 0.06f), v3(xb + 0.02f, s.belt, zb - 0.06f), v3(xb + 0.02f, s.belt, zb + 0.06f), v3(xb - 0.02f, s.belt, zb + 0.06f),
                         v3(xt - 0.02f, s.roof, zb - 0.06f), v3(xt + 0.02f, s.roof, zb - 0.06f), v3(xt + 0.02f, s.roof, zb + 0.06f), v3(xt - 0.02f, s.roof, zb + 0.06f)}, p);
        }
        if (s.roofBar) {
            for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * gt - 0.03f, s.roof + 0.04f, zrb + 0.1f), v3(sg * gt + 0.03f, s.roof + 0.09f, zrf - 0.1f), DARK);
        }
        if (s.roofSign.a) m.body.box(v3(-0.25f, s.roof + 0.04f, 0.5f * (zrf + zrb) - 0.12f), v3(0.25f, s.roof + 0.24f, 0.5f * (zrf + zrb) + 0.12f), s.roofSign);
    }
    if (s.bed) {  // pickup bed: a dark floor between the side walls
        m.body.box(v3(-hw + 0.1f, s.tailY + 0.005f, zr + 0.12f), v3(hw - 0.1f, s.tailY + 0.02f, zrear - 0.05f), rgb(30, 30, 32));
        for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * hw - 0.07f, s.tailY, zr + 0.06f), v3(sg * hw + 0.0f, s.tailY + 0.06f, zrear), shade(p, 0.9f));
    }
    // bumpers, grille, mirrors
    m.body.box(v3(-hw + 0.02f, s.clear, zf - 0.08f), v3(hw - 0.02f, s.clear + 0.2f, zf + 0.04f), DARK);
    m.body.box(v3(-hw + 0.02f, s.clear, zr - 0.04f), v3(hw - 0.02f, s.clear + 0.2f, zr + 0.08f), DARK);
    m.body.box(v3(-hw * 0.45f, s.clear + 0.22f, zf - 0.1f), v3(hw * 0.45f, s.noseY - 0.08f, zf - 0.03f), rgb(25, 25, 28));
    for (float sg : {-1.f, 1.f}) {
        float a = sg * (hw - 0.05f), b = sg * (hw + 0.1f);
        m.body.box(v3(std::min(a, b), s.belt, zws - 0.15f), v3(std::max(a, b), s.belt + 0.1f, zws - 0.05f), p);
    }
    if (s.sideIntakes)
        for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * hw - 0.02f, s.clear + 0.2f, zrb - 0.2f), v3(sg * hw + 0.02f, s.belt - 0.12f, zrb + 0.5f), rgb(20, 20, 22));
    if (s.spoiler) {
        m.body.box(v3(-hw + 0.08f, s.tailY + 0.22f, zr + 0.05f), v3(hw - 0.08f, s.tailY + 0.26f, zr + 0.35f), shade(p, 0.7f));
        for (float sg : {-0.55f, 0.55f}) m.body.box(v3(sg - 0.03f, s.tailY - 0.02f, zr + 0.15f), v3(sg + 0.03f, s.tailY + 0.23f, zr + 0.25f), DARK);
    }
    // lights
    float hy = std::max(s.clear + 0.3f, s.noseY - 0.13f);
    for (float sg : {-1.f, 1.f}) {
        m.glow.box(v3(sg * (hw - 0.22f) - 0.17f, hy, zf - 0.13f), v3(sg * (hw - 0.22f) + 0.17f, hy + 0.09f, zf - 0.01f), HEAD);
        m.glow.box(v3(sg * (hw - 0.18f) - 0.15f, s.tailY - 0.17f, zr), v3(sg * (hw - 0.18f) + 0.15f, s.tailY - 0.07f, zr + 0.1f), TAIL);
    }
    m.headL = v3(-(hw - 0.22f), hy, zf); m.headR = v3(hw - 0.22f, hy, zf);
    m.tailL = v3(-(hw - 0.18f), s.tailY - 0.12f, zr); m.tailR = v3(hw - 0.18f, s.tailY - 0.12f, zr);
    // wheels
    m.wheelR = s.wheelR;
    m.wheel = makeWheel(s.wheelR, s.wheelW, s.rim);
    float wx = hw - s.wheelW / 2 + 0.02f;
    for (float sz : {-1.f, 1.f})
        for (float sx : {-1.f, 1.f}) m.wheels.push_back(v3(sx * wx, s.wheelR, sz * s.wheelbase / 2 + (sz > 0 ? 0.05f : 0.f)));
    return m;
}

// an open-wheel single-seater (the Formula 1 V8)
inline vmodel buildOpenWheeler(col paint, col accent) {
    vmodel m;
    m.name = "open-wheeler";
    m.headlights = false;  // a race car: only the rain light at the back
    m.L = 4.6f; m.W = 1.8f; m.H = 0.95f;
    // nose cone, monocoque, engine cover, sidepods
    m.body.slab(0.09f, 0.06f, 0.12f, 0.3f, 1.2f, 2.3f, 1.2f, 2.2f, paint);
    m.body.slab(0.32f, 0.25f, 0.06f, 0.55f, -0.5f, 1.25f, -0.4f, 1.2f, paint);
    m.body.slab(0.42f, 0.3f, 0.06f, 0.45f, -1.2f, 0.5f, -1.0f, 0.35f, accent);
    m.body.slab(0.25f, 0.08f, 0.3f, 0.92f, -1.9f, 0.1f, -1.4f, -0.05f, paint);  // airbox and engine cover
    m.body.slab(0.12f, 0.12f, 0.1f, 0.4f, -2.1f, -1.2f, -2.1f, -1.2f, DARK);     // gearbox
    // cockpit and the driver's helmet
    m.body.box(v3(-0.2f, 0.5f, 0.15f), v3(0.2f, 0.58f, 0.85f), rgb(20, 20, 22));
    m.body.blob(v3(0, 0.66f, 0.38f), v3(0.13f, 0.13f, 0.15f), rgb(250, 210, 30));
    m.body.box(v3(-0.1f, 0.6f, 0.47f), v3(0.1f, 0.68f, 0.53f), GLASS);
    // wings
    m.body.box(v3(-0.85f, 0.08f, 1.95f), v3(0.85f, 0.12f, 2.3f), accent);
    for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * 0.85f - 0.02f, 0.06f, 1.9f), v3(sg * 0.85f + 0.02f, 0.25f, 2.32f), paint);
    m.body.box(v3(-0.5f, 0.75f, -2.3f), v3(0.5f, 0.8f, -1.95f), accent);
    m.body.box(v3(-0.5f, 0.62f, -2.28f), v3(0.5f, 0.66f, -2.05f), accent);
    for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * 0.5f - 0.02f, 0.3f, -2.32f), v3(sg * 0.5f + 0.02f, 0.85f, -1.95f), paint);
    // suspension arms
    for (float sg : {-1.f, 1.f}) {
        m.body.slab(0.02f, 0.02f, 0.28f, 0.3f, 1.35f, 1.45f, 1.35f, 1.45f, DARK, sg * 0.45f);
        m.body.box(v3(sg > 0 ? 0.15f : -0.7f, 0.28f, 1.37f), v3(sg > 0 ? 0.7f : -0.15f, 0.31f, 1.43f), DARK);
        m.body.box(v3(sg > 0 ? 0.25f : -0.7f, 0.28f, -1.37f), v3(sg > 0 ? 0.7f : -0.25f, 0.31f, -1.31f), DARK);
    }
    m.glow.box(v3(-0.06f, 0.18f, -2.22f), v3(0.06f, 0.28f, -2.16f), TAIL);
    m.tailL = m.tailR = v3(0, 0.23f, -2.2f);
    m.headL = v3(-0.3f, 0.3f, 2.2f); m.headR = v3(0.3f, 0.3f, 2.2f);
    m.wheelR = 0.33f;
    m.wheel = makeWheel(0.33f, 0.34f, rgb(60, 60, 64));
    for (float sz : {-1.f, 1.f})
        for (float sx : {-1.f, 1.f}) m.wheels.push_back(v3(sx * 0.78f, 0.33f, sz > 0 ? 1.4f : -1.34f));
    return m;
}

// ---- trucks and buses ------------------------------------------------------------------------
inline void cabFront(vmodel &m, float hw, float z0, float z1, float y0, float y1, col paint) {
    // a flat-fronted cab: body below the windscreen, windscreen, roof
    m.body.box(v3(-hw, y0, z0), v3(hw, y0 + (y1 - y0) * 0.5f, z1), paint);
    m.body.slab(hw - 0.02f, hw - 0.06f, y0 + (y1 - y0) * 0.5f, y1 - 0.12f, z0, z1 - 0.02f, z0, z1 - 0.18f, GLASS);
    m.body.box(v3(-hw, y1 - 0.12f, z0), v3(hw, y1, z1 - 0.15f), paint);
    m.body.box(v3(-hw + 0.1f, y0 - 0.05f, z1 - 0.05f), v3(hw - 0.1f, y0 + 0.35f, z1 + 0.08f), DARK);
}

inline vmodel buildBoxTruck(col cabPaint, col boxPaint) {
    vmodel m;
    m.name = "box truck";
    m.L = 7.2f; m.W = 2.35f; m.H = 3.3f;
    float hw = 1.17f;
    cabFront(m, hw - 0.05f, 1.6f, 3.6f, 0.55f, 2.6f, cabPaint);
    m.body.box(v3(-hw, 0.75f, -3.6f), v3(hw, 3.3f, 1.5f), boxPaint);
    m.body.box(v3(-hw + 0.1f, 0.4f, -3.6f), v3(hw - 0.1f, 0.75f, 3.0f), DARK);  // chassis
    m.body.box(v3(-hw - 0.01f, 3.0f, -3.55f), v3(hw + 0.01f, 3.08f, 1.45f), shade(boxPaint, 0.8f));
    for (float sg : {-1.f, 1.f}) {
        m.glow.box(v3(sg * (hw - 0.3f) - 0.15f, 0.75f, 3.55f), v3(sg * (hw - 0.3f) + 0.15f, 0.9f, 3.62f), HEAD);
        m.glow.box(v3(sg * (hw - 0.2f) - 0.12f, 0.8f, -3.66f), v3(sg * (hw - 0.2f) + 0.12f, 1.0f, -3.6f), TAIL);
    }
    m.headL = v3(-0.85f, 0.8f, 3.6f); m.headR = v3(0.85f, 0.8f, 3.6f);
    m.tailL = v3(-0.95f, 0.9f, -3.6f); m.tailR = v3(0.95f, 0.9f, -3.6f);
    m.wheelR = 0.5f;
    m.wheel = makeWheel(0.5f, 0.32f, rgb(150, 150, 155));
    for (float sx : {-1.f, 1.f}) {
        m.wheels.push_back(v3(sx * 0.98f, 0.5f, 2.6f));
        m.wheels.push_back(v3(sx * 0.98f, 0.5f, -2.2f));
    }
    return m;
}

inline vmodel buildSemi(col cabPaint, col trailerPaint) {
    vmodel m;
    m.name = "semi";
    m.L = 16.2f; m.W = 2.5f; m.H = 4.0f;
    float hw = 1.25f;
    // conventional cab: bonnet, cab, sleeper, exhaust stacks
    m.body.slab(hw - 0.25f, hw - 0.35f, 0.7f, 1.75f, 5.4f, 8.1f, 5.4f, 7.9f, cabPaint);
    m.body.box(v3(-0.75f, 0.6f, 7.85f), v3(0.75f, 1.6f, 8.12f), CHROME);  // grille
    cabFront(m, hw - 0.05f, 4.0f, 5.45f, 0.75f, 3.1f, cabPaint);
    m.body.box(v3(-hw + 0.05f, 0.75f, 2.9f), v3(hw - 0.05f, 3.3f, 4.05f), shade(cabPaint, 0.9f));
    for (float sg : {-1.f, 1.f}) m.body.cylY(v3(sg * (hw - 0.05f), 1.2f, 3.95f), 0.08f, 0.08f, 2.7f, CHROME, 6);
    m.body.box(v3(-hw + 0.15f, 0.4f, 0.5f), v3(hw - 0.15f, 0.75f, 8.0f), DARK);  // chassis
    // trailer
    m.body.box(v3(-hw, 1.2f, -8.1f), v3(hw, 4.0f, 2.8f), trailerPaint);
    m.body.box(v3(-hw - 0.01f, 1.2f, -8.05f), v3(hw + 0.01f, 1.4f, 2.75f), shade(trailerPaint, 0.7f));
    m.body.box(v3(-hw + 0.1f, 0.6f, -1.0f), v3(-hw + 0.15f, 1.2f, 1.0f), DARK);
    for (float sg : {-1.f, 1.f}) {
        m.glow.box(v3(sg * (hw - 0.4f) - 0.15f, 0.9f, 8.05f), v3(sg * (hw - 0.4f) + 0.15f, 1.05f, 8.15f), HEAD);
        m.glow.box(v3(sg * (hw - 0.2f) - 0.12f, 1.25f, -8.16f), v3(sg * (hw - 0.2f) + 0.12f, 1.45f, -8.1f), TAIL);
    }
    m.headL = v3(-0.85f, 1.0f, 8.1f); m.headR = v3(0.85f, 1.0f, 8.1f);
    m.tailL = v3(-1.05f, 1.35f, -8.1f); m.tailR = v3(1.05f, 1.35f, -8.1f);
    m.wheelR = 0.52f;
    m.wheel = makeWheel(0.52f, 0.36f, rgb(160, 160, 165));
    for (float sx : {-1.f, 1.f})
        for (float z : {7.0f, 1.9f, 0.7f, -5.6f, -6.8f}) m.wheels.push_back(v3(sx * 1.02f, 0.52f, z));
    return m;
}

inline vmodel buildBus(col paint) {
    vmodel m;
    m.name = "bus";
    m.L = 11.5f; m.W = 2.5f; m.H = 3.2f;
    float hw = 1.25f;
    m.body.box(v3(-hw, 0.35f, -5.75f), v3(hw, 1.35f, 5.75f), paint);
    m.body.box(v3(-hw - 0.01f, 1.35f, -5.6f), v3(hw + 0.01f, 2.45f, 5.4f), GLASS);  // window band
    m.body.box(v3(-hw, 2.45f, -5.75f), v3(hw, 3.2f, 5.6f), paint);
    m.body.slab(hw, hw - 0.03f, 1.35f, 2.95f, 5.3f, 5.75f, 5.3f, 5.55f, GLASS);       // windscreen
    for (float z = -4.5f; z < 5.f; z += 1.5f)
        for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * hw - 0.02f, 1.35f, z - 0.05f), v3(sg * hw + 0.02f, 2.45f, z + 0.05f), paint);
    m.body.box(v3(hw - 0.01f, 0.4f, 3.6f), v3(hw + 0.02f, 2.5f, 4.7f), rgb(30, 30, 34));  // door
    m.body.box(v3(-hw + 0.05f, 0.3f, -5.85f), v3(hw - 0.05f, 0.6f, -5.7f), DARK);
    m.body.box(v3(-hw + 0.05f, 0.3f, 5.7f), v3(hw - 0.05f, 0.6f, 5.85f), DARK);
    m.body.box(v3(-0.8f, 2.95f, 5.55f), v3(0.8f, 3.15f, 5.77f), rgb(20, 20, 20));
    m.glow.box(v3(-0.7f, 2.98f, 5.7f), v3(0.7f, 3.12f, 5.79f), AMBER);  // destination board
    for (float sg : {-1.f, 1.f}) {
        m.glow.box(v3(sg * (hw - 0.3f) - 0.15f, 0.65f, 5.72f), v3(sg * (hw - 0.3f) + 0.15f, 0.8f, 5.8f), HEAD);
        m.glow.box(v3(sg * (hw - 0.2f) - 0.1f, 0.7f, -5.8f), v3(sg * (hw - 0.2f) + 0.1f, 1.1f, -5.74f), TAIL);
    }
    m.headL = v3(-0.95f, 0.7f, 5.75f); m.headR = v3(0.95f, 0.7f, 5.75f);
    m.tailL = v3(-1.05f, 0.9f, -5.75f); m.tailR = v3(1.05f, 0.9f, -5.75f);
    m.wheelR = 0.5f;
    m.wheel = makeWheel(0.5f, 0.3f, rgb(170, 170, 175));
    for (float sx : {-1.f, 1.f}) {
        m.wheels.push_back(v3(sx * 1.0f, 0.5f, 3.6f));
        m.wheels.push_back(v3(sx * 1.0f, 0.5f, -3.0f));
    }
    return m;
}

// ---- bikes ---------------------------------------------------------------------------------
enum class bikeStyle { sport, cruiser, underbone };

inline void addRider(vmodel &m, bikeStyle st, col suit, col helmet) {
    col boots = rgb(25, 25, 28);
    float seatY, hipZ, shZ, shY, barZ, barY, pegZ;
    if (st == bikeStyle::sport) { seatY = 0.86f; hipZ = -0.38f; shZ = 0.12f; shY = 1.3f; barZ = 0.42f; barY = 1.0f; pegZ = -0.25f; }
    else if (st == bikeStyle::cruiser) { seatY = 0.72f; hipZ = -0.35f; shZ = -0.3f; shY = 1.38f; barZ = 0.45f; barY = 1.12f; pegZ = 0.35f; }
    else { seatY = 0.78f; hipZ = -0.3f; shZ = -0.15f; shY = 1.35f; barZ = 0.38f; barY = 1.02f; pegZ = 0.05f; }
    // torso from the hips to the shoulders
    m.body.hexa({v3(-0.17f, seatY, hipZ - 0.12f), v3(0.17f, seatY, hipZ - 0.12f), v3(0.17f, seatY, hipZ + 0.14f), v3(-0.17f, seatY, hipZ + 0.14f),
                 v3(-0.2f, shY, shZ - 0.12f), v3(0.2f, shY, shZ - 0.12f), v3(0.2f, shY, shZ + 0.1f), v3(-0.2f, shY, shZ + 0.1f)}, suit);
    m.body.blob(v3(0, shY + 0.17f, shZ + 0.06f), v3(0.14f, 0.15f, 0.16f), helmet, 5, 8);
    m.body.box(v3(-0.09f, shY + 0.13f, shZ + 0.15f), v3(0.09f, shY + 0.21f, shZ + 0.22f), GLASS);  // visor
    for (float sg : {-1.f, 1.f}) {
        // arm: shoulder to the bar
        float xs = sg * 0.2f, xb = sg * 0.3f;
        m.body.hexa({v3(xs - 0.05f, shY - 0.08f, shZ - 0.04f), v3(xs + 0.05f, shY - 0.08f, shZ - 0.04f), v3(xs + 0.05f, shY - 0.08f, shZ + 0.06f), v3(xs - 0.05f, shY - 0.08f, shZ + 0.06f),
                     v3(xb - 0.045f, barY, barZ - 0.05f), v3(xb + 0.045f, barY, barZ - 0.05f), v3(xb + 0.045f, barY + 0.08f, barZ + 0.04f), v3(xb - 0.045f, barY + 0.08f, barZ + 0.04f)}, suit);
        // leg: hip to knee to peg
        float xk = sg * 0.24f, kneeZ = (st == bikeStyle::cruiser) ? 0.15f : hipZ + 0.42f, kneeY = seatY - (st == bikeStyle::sport ? 0.05f : 0.12f);
        m.body.hexa({v3(sg * 0.1f - 0.07f, seatY, hipZ - 0.05f), v3(sg * 0.1f + 0.07f, seatY, hipZ - 0.05f), v3(sg * 0.1f + 0.07f, seatY + 0.12f, hipZ + 0.1f), v3(sg * 0.1f - 0.07f, seatY + 0.12f, hipZ + 0.1f),
                     v3(xk - 0.06f, kneeY, kneeZ - 0.06f), v3(xk + 0.06f, kneeY, kneeZ - 0.06f), v3(xk + 0.06f, kneeY + 0.1f, kneeZ + 0.06f), v3(xk - 0.06f, kneeY + 0.1f, kneeZ + 0.06f)}, suit);
        m.body.hexa({v3(xk - 0.055f, kneeY, kneeZ - 0.06f), v3(xk + 0.055f, kneeY, kneeZ - 0.06f), v3(xk + 0.055f, kneeY + 0.1f, kneeZ + 0.05f), v3(xk - 0.055f, kneeY + 0.1f, kneeZ + 0.05f),
                     v3(sg * 0.2f - 0.05f, 0.35f, pegZ - 0.08f), v3(sg * 0.2f + 0.05f, 0.35f, pegZ - 0.08f), v3(sg * 0.2f + 0.05f, 0.42f, pegZ + 0.1f), v3(sg * 0.2f - 0.05f, 0.42f, pegZ + 0.1f)}, boots);
    }
}

inline vmodel buildBike(bikeStyle st, col paint, col accent, col suit, col helmet) {
    vmodel m;
    m.bike = true;
    m.name = st == bikeStyle::sport ? "sport bike" : st == bikeStyle::cruiser ? "cruiser" : "underbone";
    float r = st == bikeStyle::cruiser ? 0.33f : st == bikeStyle::sport ? 0.31f : 0.28f;
    float w = st == bikeStyle::cruiser ? 0.2f : st == bikeStyle::sport ? 0.17f : 0.1f;
    float zw = st == bikeStyle::cruiser ? 0.81f : st == bikeStyle::sport ? 0.71f : 0.62f;
    m.L = 2 * zw + 2 * r; m.W = st == bikeStyle::cruiser ? 0.95f : 0.75f; m.H = 1.5f;
    m.wheelR = r;
    m.wheel = makeWheel(r, w, st == bikeStyle::cruiser ? CHROME : rgb(40, 40, 44), 14);
    m.wheels = {v3(0, r, zw), v3(0, r, -zw)};
    // fork (front axle up to the steering head) and swingarm
    float headZ = zw - 0.3f, headY = st == bikeStyle::cruiser ? 0.95f : 0.9f;
    for (float sg : {-1.f, 1.f})
        m.body.hexa({v3(sg * 0.1f - 0.025f, r, zw - 0.025f), v3(sg * 0.1f + 0.025f, r, zw - 0.025f), v3(sg * 0.1f + 0.025f, r, zw + 0.025f), v3(sg * 0.1f - 0.025f, r, zw + 0.025f),
                     v3(sg * 0.1f - 0.025f, headY, headZ - 0.025f), v3(sg * 0.1f + 0.025f, headY, headZ - 0.025f), v3(sg * 0.1f + 0.025f, headY, headZ + 0.025f), v3(sg * 0.1f - 0.025f, headY, headZ + 0.025f)},
                    st == bikeStyle::sport ? rgb(200, 160, 40) : CHROME);
    for (float sg : {-1.f, 1.f}) m.body.box(v3(sg * 0.1f - 0.025f, r - 0.03f, -zw), v3(sg * 0.1f + 0.025f, r + 0.05f, -0.05f), DARK);
    // handlebar
    m.body.box(v3(-0.34f, headY + 0.05f, headZ - 0.03f), v3(0.34f, headY + 0.09f, headZ + 0.02f), DARK);
    if (st == bikeStyle::sport) {
        m.body.slab(0.13f, 0.08f, 0.32f, 0.72f, -0.2f, 0.45f, -0.15f, 0.4f, rgb(60, 60, 64));          // engine
        m.body.hexa({v3(-0.2f, 0.36f, 0.1f), v3(0.2f, 0.36f, 0.1f), v3(0.08f, 0.55f, 0.95f), v3(-0.08f, 0.55f, 0.95f),
                     v3(-0.24f, 0.92f, 0.2f), v3(0.24f, 0.92f, 0.2f), v3(0.1f, 0.9f, 0.82f), v3(-0.1f, 0.9f, 0.82f)}, paint);  // fairing
        m.body.slab(0.1f, 0.06f, 0.9f, 1.08f, 0.38f, 0.78f, 0.38f, 0.55f, GLASS);                         // screen
        m.body.slab(0.19f, 0.15f, 0.72f, 0.98f, -0.08f, 0.38f, -0.05f, 0.3f, accent);                     // tank
        m.body.box(v3(-0.14f, 0.8f, -0.6f), v3(0.14f, 0.87f, -0.06f), rgb(25, 25, 28));                   // seat
        m.body.slab(0.12f, 0.05f, 0.78f, 1.0f, -0.98f, -0.45f, -0.95f, -0.6f, paint);                     // tail
        m.body.slab(0.07f, 0.06f, 0.38f, 0.5f, -0.75f, -0.1f, -0.7f, -0.15f, CHROME, 0.16f);              // exhaust
        m.glow.box(v3(-0.1f, 0.6f, 0.92f), v3(0.1f, 0.7f, 0.97f), HEAD);
        m.glow.box(v3(-0.06f, 0.84f, -0.99f), v3(0.06f, 0.9f, -0.95f), TAIL);
        m.headL = m.headR = v3(0, 0.65f, 0.95f);
        m.tailL = m.tailR = v3(0, 0.87f, -0.97f);
    } else if (st == bikeStyle::cruiser) {
        m.body.slab(0.16f, 0.12f, 0.3f, 0.75f, -0.35f, 0.4f, -0.3f, 0.35f, CHROME);                     // V-twin
        m.body.slab(0.2f, 0.15f, 0.72f, 0.95f, -0.05f, 0.5f, 0.0f, 0.45f, paint);                       // tank
        m.body.box(v3(-0.18f, 0.66f, -0.6f), v3(0.18f, 0.76f, -0.05f), rgb(30, 22, 18));                // seat
        m.body.hexa({v3(-0.45f, 0.8f, 0.45f), v3(0.45f, 0.8f, 0.45f), v3(0.3f, 0.82f, 0.72f), v3(-0.3f, 0.82f, 0.72f),
                     v3(-0.4f, 1.12f, 0.45f), v3(0.4f, 1.12f, 0.45f), v3(0.25f, 1.1f, 0.65f), v3(-0.25f, 1.1f, 0.65f)}, paint);  // batwing
        m.body.slab(0.3f, 0.22f, 1.1f, 1.3f, 0.45f, 0.6f, 0.43f, 0.5f, GLASS);
        for (float sg : {-1.f, 1.f}) {
            m.body.box(v3(sg * 0.32f - 0.14f, 0.45f, -0.95f), v3(sg * 0.32f + 0.14f, 0.85f, -0.35f), paint);  // saddlebags
            m.body.slab(0.05f, 0.05f, 0.3f, 0.4f, -1.1f, 0.2f, -1.1f, 0.2f, CHROME, sg * 0.2f);              // pipes
        }
        m.body.slab(0.18f, 0.14f, 0.55f, 0.75f, -1.05f, -0.5f, -1.0f, -0.55f, paint);                    // rear fender
        m.glow.box(v3(-0.12f, 0.85f, 0.72f), v3(0.12f, 0.97f, 0.78f), HEAD);
        m.glow.box(v3(-0.1f, 0.68f, -1.07f), v3(0.1f, 0.74f, -1.03f), TAIL);
        m.headL = m.headR = v3(0, 0.9f, 0.76f);
        m.tailL = m.tailR = v3(0, 0.71f, -1.05f);
    } else {
        m.body.hexa({v3(-0.2f, 0.4f, 0.25f), v3(0.2f, 0.4f, 0.25f), v3(0.18f, 0.45f, 0.45f), v3(-0.18f, 0.45f, 0.45f),
                     v3(-0.2f, 0.95f, 0.3f), v3(0.2f, 0.95f, 0.3f), v3(0.15f, 0.95f, 0.45f), v3(-0.15f, 0.95f, 0.45f)}, paint);  // leg shield
        m.body.box(v3(-0.1f, 0.32f, -0.2f), v3(0.1f, 0.55f, 0.3f), rgb(70, 70, 74));                    // underbone and engine
        m.body.slab(0.15f, 0.13f, 0.6f, 0.78f, -0.75f, 0.0f, -0.72f, -0.02f, paint);                    // body under the seat
        m.body.box(v3(-0.13f, 0.78f, -0.6f), v3(0.13f, 0.84f, -0.02f), rgb(25, 25, 28));
        m.body.slab(0.1f, 0.06f, 0.95f, 1.05f, 0.25f, 0.45f, 0.28f, 0.4f, accent);                      // headlight cowl
        m.body.slab(0.04f, 0.04f, 0.3f, 0.38f, -0.75f, -0.1f, -0.75f, -0.1f, CHROME, 0.14f);
        m.glow.box(v3(-0.07f, 0.97f, 0.44f), v3(0.07f, 1.03f, 0.47f), HEAD);
        m.glow.box(v3(-0.06f, 0.7f, -0.78f), v3(0.06f, 0.76f, -0.74f), TAIL);
        m.headL = m.headR = v3(0, 1.0f, 0.46f);
        m.tailL = m.tailR = v3(0, 0.73f, -0.76f);
    }
    addRider(m, st, suit, helmet);
    return m;
}

// ---- the catalogue ---------------------------------------------------------------------------
inline carShape hatchShape(col paint) {
    carShape s;
    s.L = 4.0f; s.W = 1.72f; s.belt = 0.98f; s.roof = 1.52f; s.noseY = 0.78f; s.tailY = 1.0f;
    s.ws = 0.7f; s.roofFront = 1.45f; s.roofBack = 3.55f; s.rearBase = 3.85f; s.wheelbase = 2.5f; s.wheelR = 0.3f;
    s.paint = paint;
    return s;
}
inline carShape sedanShape(col paint) {
    carShape s;
    s.L = 4.6f; s.W = 1.8f; s.belt = 0.92f; s.roof = 1.44f; s.noseY = 0.75f; s.tailY = 0.95f;
    s.ws = 1.05f; s.roofFront = 1.85f; s.roofBack = 3.15f; s.rearBase = 3.7f; s.wheelbase = 2.7f;
    s.paint = paint;
    return s;
}
inline carShape suvShape(col paint) {
    carShape s;
    s.L = 4.7f; s.W = 1.9f; s.clear = 0.3f; s.belt = 1.15f; s.roof = 1.75f; s.noseY = 1.0f; s.tailY = 1.15f;
    s.ws = 0.95f; s.roofFront = 1.65f; s.roofBack = 4.4f; s.rearBase = 4.55f; s.wheelbase = 2.8f; s.wheelR = 0.38f; s.wheelW = 0.26f;
    s.paint = paint; s.roofBar = true;
    return s;
}
inline carShape vanShape(col paint) {
    carShape s;
    s.L = 5.2f; s.W = 1.95f; s.clear = 0.25f; s.belt = 1.15f; s.roof = 2.1f; s.noseY = 0.95f; s.tailY = 1.2f;
    s.ws = 0.65f; s.roofFront = 1.4f; s.roofBack = 5.05f; s.rearBase = 5.12f; s.wheelbase = 3.2f; s.wheelR = 0.34f;
    s.paint = paint;
    return s;
}
inline carShape pickupShape(col paint) {
    carShape s;
    s.L = 5.4f; s.W = 1.95f; s.clear = 0.32f; s.belt = 1.18f; s.roof = 1.85f; s.noseY = 1.1f; s.tailY = 1.18f;
    s.ws = 1.4f; s.roofFront = 2.05f; s.roofBack = 3.0f; s.rearBase = 3.1f; s.wheelbase = 3.3f; s.wheelR = 0.4f; s.wheelW = 0.28f;
    s.paint = paint; s.bed = true;
    return s;
}
inline carShape coupeShape(col paint) {
    carShape s;
    s.L = 4.6f; s.W = 1.8f; s.clear = 0.14f; s.belt = 0.86f; s.roof = 1.33f; s.noseY = 0.66f; s.tailY = 0.92f;
    s.ws = 1.25f; s.roofFront = 2.0f; s.roofBack = 3.0f; s.rearBase = 3.95f; s.wheelbase = 2.68f; s.wheelR = 0.33f; s.wheelW = 0.25f;
    s.paint = paint;
    return s;
}
inline carShape superShape(col paint) {
    carShape s;
    s.L = 4.5f; s.W = 1.9f; s.clear = 0.11f; s.belt = 0.8f; s.roof = 1.2f; s.noseY = 0.55f; s.tailY = 0.88f;
    s.ws = 1.45f; s.roofFront = 2.1f; s.roofBack = 2.95f; s.rearBase = 3.95f; s.wheelbase = 2.6f; s.wheelR = 0.34f; s.wheelW = 0.27f;
    s.paint = paint; s.sideIntakes = true;
    return s;
}
inline carShape hyperShape(col paint) {
    carShape s = superShape(paint);
    s.L = 4.3f; s.W = 2.0f; s.belt = 0.74f; s.roof = 1.12f; s.noseY = 0.48f; s.tailY = 0.85f;
    s.ws = 1.35f; s.roofFront = 1.95f; s.roofBack = 2.7f; s.rearBase = 3.9f; s.spoiler = true;
    return s;
}

// the player's model for an engine of the simulator (by its id), so every engine drives a body that
// fits it
inline vmodel playerModelFor(const std::string &id, bool bike) {
    const col suit = rgb(30, 30, 36);
    if (id == "inline4") return buildCar(hatchShape(rgb(30, 90, 200)), "hatchback");
    if (id == "rs3") { carShape s = hatchShape(rgb(70, 150, 90)); s.L = 4.4f; s.roof = 1.42f; s.belt = 0.92f; s.noseY = 0.7f; s.clear = 0.13f; s.wheelR = 0.33f; s.wheelW = 0.25f; s.wheelbase = 2.63f; s.ws = 1.0f; s.roofFront = 1.75f; s.roofBack = 3.85f; s.rearBase = 4.15f; s.spoiler = true; s.rim = rgb(50, 50, 55); return buildCar(s, "sport hatch"); }
    if (id == "agera-r") { carShape s = hyperShape(rgb(245, 120, 20)); s.rim = rgb(40, 40, 44); return buildCar(s, "hypercar"); }
    if (id == "laferrari") { carShape s = hyperShape(rgb(190, 10, 18)); s.L = 4.7f; s.W = 1.99f; s.roof = 1.12f; s.noseY = 0.46f; s.wheelbase = 2.65f; s.wheelR = 0.35f; s.wheelW = 0.29f; s.ws = 1.55f; s.roofFront = 2.15f; s.roofBack = 2.9f; s.rearBase = 4.3f; s.rim = rgb(35, 35, 38); return buildCar(s, "hypercar"); }
    if (id == "lfa") { carShape s = superShape(rgb(235, 235, 240)); s.spoiler = true; s.rim = rgb(60, 60, 66); return buildCar(s, "supercar"); }
    if (id == "rb26") { carShape s = coupeShape(rgb(40, 70, 170)); s.spoiler = true; s.rim = rgb(150, 150, 155); return buildCar(s, "coupe"); }
    if (id == "mustang-v6") { carShape s = coupeShape(rgb(200, 25, 30)); s.L = 4.8f; s.noseY = 0.74f; s.ws = 1.55f; s.roofFront = 2.25f; s.roofBack = 3.25f; s.rearBase = 4.15f; return buildCar(s, "muscle car"); }
    if (id == "ca2006") return buildOpenWheeler(rgb(25, 50, 140), rgb(235, 235, 240));
    if (id == "road-glide") return buildBike(bikeStyle::cruiser, rgb(20, 20, 24), rgb(20, 20, 24), rgb(50, 40, 32), rgb(20, 20, 20));
    if (id == "mxking") return buildBike(bikeStyle::underbone, rgb(30, 70, 190), rgb(230, 230, 235), rgb(40, 40, 60), rgb(230, 230, 235));
    if (id == "v4") return buildBike(bikeStyle::sport, rgb(205, 20, 25), rgb(205, 20, 25), suit, rgb(205, 20, 25));
    if (id == "rsv4") return buildBike(bikeStyle::sport, rgb(25, 25, 28), rgb(190, 20, 30), suit, rgb(190, 20, 30));
    if (id == "s1000rr") return buildBike(bikeStyle::sport, rgb(235, 235, 240), rgb(30, 70, 190), suit, rgb(235, 235, 240));
    if (id == "h2") return buildBike(bikeStyle::sport, rgb(120, 125, 130), rgb(30, 160, 60), suit, rgb(40, 40, 44));
    if (id == "zx10r") return buildBike(bikeStyle::sport, rgb(60, 190, 40), rgb(25, 25, 28), suit, rgb(60, 190, 40));
    if (id == "f4rr") return buildBike(bikeStyle::sport, rgb(190, 20, 30), rgb(190, 192, 198), suit, rgb(190, 192, 198));
    if (bike) return buildBike(bikeStyle::sport, rgb(240, 200, 30), rgb(25, 25, 28), suit, rgb(240, 200, 30));
    return buildCar(sedanShape(rgb(180, 180, 185)), "sedan");
}

// the player's tyres: peak friction coefficient on a dry road (the world scales it). Sporty cars on
// stickier rubber, the F1 car with its downforce averaged in, cruisers and the underbone below a
// sport bike.
inline float tyreGrip(const std::string &id, bool bike) {
    if (id == "ca2006") return 2.2f;
    if (id == "agera-r" || id == "laferrari" || id == "lfa" || id == "rs3" || id == "rb26") return 1.25f;
    if (id == "road-glide" || id == "mxking") return 1.0f;
    return bike ? 1.2f : 1.1f;
}

// the player's chassis for the two-axle handling: which wheels are driven, the share of the weight
// on the front axle, the centre of mass's height and the slip angle where the tyres grip hardest
enum class driveLayout { fwd, rwd, awd };
struct chassis {
    driveLayout drive = driveLayout::rwd;
    float frontW = 0.5f;     // share of the weight on the front axle, at rest
    float cogH = 0.5f;       // m above the road
    float slipPeak = 0.12f;  // rad: the tyres' peak (more is a slide)
    float awdRear = 0.6f;    // all-wheel drive: share of the drive to the rear
    float brakeFront = 0.65f; // share of the braking on the front axle (the AUTO split follows the loads; this when they say nothing)
    float rearGrip = 1.25f;  // the rear tyres' sideways grip against the front's: well more, so the car
                             // understeers at the limit and the tail stays put (forgiving, if not a racer's set-up)
};
inline chassis chassisFor(const std::string &id, bool bike) {
    auto is = [&](const char *p) { return id.rfind(p, 0) == 0; };  // tuned versions share the base's
    chassis c;
    if (bike) {
        c.drive = driveLayout::rwd; c.cogH = 0.70f; c.slipPeak = 0.15f; c.brakeFront = 0.7f; c.rearGrip = 1.1f;
        c.frontW = is("road-glide") ? 0.45f : is("mxking") ? 0.42f : 0.52f;
        return c;
    }
    if (is("inline4")) { c.drive = driveLayout::fwd; c.frontW = 0.62f; c.cogH = 0.55f; }          // Honda Fit
    else if (is("rs3")) { c.drive = driveLayout::awd; c.frontW = 0.59f; c.cogH = 0.50f; c.awdRear = 0.5f; }  // quattro, front-heavy
    else if (is("rb26")) { c.drive = driveLayout::awd; c.frontW = 0.56f; c.cogH = 0.48f; c.awdRear = 0.7f; } // ATTESA: rear-biased
    else if (is("mustang")) { c.frontW = 0.55f; c.cogH = 0.52f; }
    else if (is("lfa")) { c.frontW = 0.48f; c.cogH = 0.45f; }                                     // front-mid V10, rear transaxle
    else if (is("agera") || is("laferrari")) { c.frontW = 0.42f; c.cogH = 0.40f; }               // mid-engined
    else if (is("ca2006")) { c.frontW = 0.50f; c.cogH = 0.30f; c.slipPeak = 0.11f; c.rearGrip = 1.4f; c.brakeFront = 0.78f; }  // F1: low, tail planted
    else { c.frontW = 0.55f; c.cogH = 0.50f; }
    return c;
}

// the traffic: kinds and their paint variants
enum class trafficKind { hatch, sedan, suv, pickup, van, taxi, bus, boxTruck, semi, bike, count };

struct trafficCatalogue {
    std::vector<std::vector<vmodel>> kinds;  // [kind][paint variant]
    void build() {
        const col paints[] = {rgb(200, 30, 35), rgb(30, 80, 180), rgb(230, 230, 235), rgb(40, 40, 45), rgb(150, 155, 160),
                              rgb(30, 130, 70), rgb(230, 180, 30), rgb(120, 30, 40), rgb(90, 140, 200), rgb(220, 110, 30)};
        kinds.assign(static_cast<int>(trafficKind::count), {});
        for (int k = 0; k < 6; k++) {
            col p = paints[(k * 3) % 10], q = paints[(k * 3 + 1) % 10], r = paints[(k * 7 + 2) % 10];
            kinds[(int)trafficKind::hatch].push_back(buildCar(hatchShape(p), "hatchback"));
            kinds[(int)trafficKind::sedan].push_back(buildCar(sedanShape(q), "sedan"));
            kinds[(int)trafficKind::suv].push_back(buildCar(suvShape(r), "SUV"));
            if (k < 4) kinds[(int)trafficKind::pickup].push_back(buildCar(pickupShape(paints[(k * 5 + 4) % 10]), "pickup"));
            if (k < 3) kinds[(int)trafficKind::van].push_back(buildCar(vanShape(k == 0 ? rgb(235, 235, 238) : paints[k * 4 % 10]), "van"));
        }
        { carShape s = sedanShape(rgb(245, 190, 20)); s.roofSign = rgb(250, 250, 240); kinds[(int)trafficKind::taxi].push_back(buildCar(s, "taxi")); }
        kinds[(int)trafficKind::bus].push_back(buildBus(rgb(240, 190, 20)));
        kinds[(int)trafficKind::bus].push_back(buildBus(rgb(30, 90, 170)));
        kinds[(int)trafficKind::boxTruck].push_back(buildBoxTruck(rgb(235, 235, 238), rgb(240, 240, 240)));
        kinds[(int)trafficKind::boxTruck].push_back(buildBoxTruck(rgb(200, 30, 35), rgb(225, 225, 228)));
        kinds[(int)trafficKind::boxTruck].push_back(buildBoxTruck(rgb(30, 80, 160), rgb(250, 200, 40)));
        kinds[(int)trafficKind::semi].push_back(buildSemi(rgb(190, 25, 30), rgb(230, 230, 232)));
        kinds[(int)trafficKind::semi].push_back(buildSemi(rgb(30, 60, 140), rgb(200, 200, 205)));
        kinds[(int)trafficKind::semi].push_back(buildSemi(rgb(240, 240, 240), rgb(50, 110, 60)));
        kinds[(int)trafficKind::bike].push_back(buildBike(bikeStyle::sport, rgb(230, 230, 235), rgb(30, 80, 180), rgb(40, 40, 50), rgb(230, 230, 235)));
        kinds[(int)trafficKind::bike].push_back(buildBike(bikeStyle::cruiser, rgb(120, 20, 25), rgb(120, 20, 25), rgb(60, 45, 35), rgb(30, 30, 30)));
        kinds[(int)trafficKind::bike].push_back(buildBike(bikeStyle::underbone, rgb(200, 30, 35), rgb(230, 230, 235), rgb(60, 60, 80), rgb(240, 200, 30)));
    }
};

}  // namespace tr
