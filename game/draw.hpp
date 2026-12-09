// drawing the world: sky, horizon, road, scenery, vehicles (with shadows, brake lights, indicators
// and, at night, headlight pools on the road). Fixed-function OpenGL, everything relative to the
// player's position along the road so the numbers stay small.
#pragma once
#include "game.hpp"

namespace tr {

struct worldRenderer {
    const environment *env = nullptr;
    scenery scen;
    mesh dyn;              // rebuilt every frame: ground, road, markings
    mesh rails;            // guard rails, 600 m of them, drawn shifted
    mesh unitBright;       // unit cube, white (scaled and tinted through its own variants)
    mesh cubeRed, cubeAmber, cubeHead, shadowQ;
    float time = 0.f;

    static mesh cube(col c) {
        mesh m;
        m.box(v3(-0.5f, -0.5f, -0.5f), v3(0.5f, 0.5f, 0.5f), c);
        return m;
    }

    void setEnvironment(const environment &e) {
        env = &e;
        scen.build(e);
        rails.clear();
        for (int k = 0; k < 160; k++) {
            float z = -80.f + k * 4.f;
            for (float sg : {-1.f, 1.f}) {
                float x = sg * (ROAD_HALF + 0.9f);
                rails.box(v3(x - 0.04f, 0.5f, z), v3(x + 0.04f, 0.78f, z + 4.f), rgb(185, 188, 195));
                rails.box(v3(x - 0.07f, 0.f, z - 0.07f), v3(x + 0.07f, 0.72f, z + 0.07f), rgb(120, 120, 126));
            }
        }
        cubeRed = cube(rgb(255, 40, 30));
        cubeAmber = cube(AMBER);
        cubeHead = cube(rgb(255, 250, 225));
        shadowQ.clear();
        shadowQ.flat(-0.5f, 0.5f, -0.5f, 0.5f, 0.f, rgb(0, 0, 0, 110));
    }

    float behind = 120.f;  // m of road drawn behind the player (see drawGame)

    void buildRoad(double pz, bool twoWay) {
        dyn.clear();
        const environment &e = *env;
        float z0 = -behind, z1 = 620.f;
        // long quads in 20 m strips: the fog is worked out per vertex, so one huge quad would tint
        // the near road with the far fog
        auto strips = [&](float x0, float x1, float y, col c) {
            for (float z = z0; z < z1; z += 20.f) dyn.flat(x0, x1, z, std::min(z + 20.f, z1), y, c);
        };
        for (float x = -700.f; x < 700.f; x += 100.f) strips(x, x + 100.f, -0.05f, e.ground);
        strips(-ROAD_HALF - 2.4f, ROAD_HALF + 2.4f, -0.02f, e.shoulder);
        strips(-ROAD_HALF - 0.4f, ROAD_HALF + 0.4f, 0.f, e.asphalt);
        // edge lines
        col line = e.line, yellow = rgb(240, 200, 40);
        for (float sg : {-1.f, 1.f}) strips(sg * (ROAD_HALF - 0.05f) - 0.08f, sg * (ROAD_HALF - 0.05f) + 0.08f, 0.01f, line);
        // lane dashes: 4 m painted every 12 m, anchored to the road so they scroll
        double first = std::floor((pz + z0) / 12.0) * 12.0;
        for (int l = 1; l < LANES; l++) {
            float x = -ROAD_HALF + LANE_W * l;
            if (twoWay && l == 2) {
                strips(x - 0.2f, x - 0.08f, 0.01f, yellow);
                strips(x + 0.08f, x + 0.2f, 0.01f, yellow);
                continue;
            }
            for (double wz = first; wz < pz + z1; wz += 12.0) {
                float rz = static_cast<float>(wz - pz);
                dyn.flat(x - 0.07f, x + 0.07f, rz, rz + 4.f, 0.01f, line);
            }
        }
        // asphalt patches for a bit of texture
        double pf = std::floor((pz + z0) / 30.0) * 30.0;
        for (double wz = pf; wz < pz + z1; wz += 30.0) {
            std::int64_t k = static_cast<std::int64_t>(wz / 30.0);
            if (hashf(k, 11) < 0.6f) continue;
            float rz = static_cast<float>(wz - pz);
            float x = -ROAD_HALF + 1.f + hashf(k, 12) * (2 * ROAD_HALF - 4.f);
            dyn.flat(x, x + 1.5f + 2.f * hashf(k, 13), rz, rz + 3.f + 6.f * hashf(k, 14), 0.004f, shade(e.asphalt, 0.94f));
        }
    }

    void drawScenery(double pz) {
        const float SEG = 20.f;
        std::int64_t i0 = static_cast<std::int64_t>(std::floor((pz - behind) / SEG));
        std::int64_t i1 = static_cast<std::int64_t>(std::floor((pz + 600.0) / SEG));
        bool city = env->style == sceneryStyle::city;
        for (std::int64_t i = i0; i <= i1; i++) {
            float zr = static_cast<float>(i * SEG - pz);
            for (int s = 0; s < 2; s++) {
                float sg = s ? 1.f : -1.f;
                // street lamps every 40 m
                if (i % 2 == 0 && (city || env->style == sceneryStyle::suburb || env->style == sceneryStyle::snow)) {
                    mat4 m = translate(v3(sg * (ROAD_HALF + 1.6f), 0.f, zr)) * rotY(sg > 0 ? 0.f : PI);
                    drawMesh(scen.lamp.lit, m);
                    drawMesh(scen.lamp.glow, m, false);
                }
                // near props
                for (int k = 0; k < 2; k++) {
                    float h = hashf(i, s * 10 + k);
                    if (h > (city ? 0.25f : 0.6f)) continue;
                    const prop &p = scen.near_[static_cast<std::size_t>(hashf(i, s * 10 + k + 3) * scen.near_.size()) % scen.near_.size()];
                    float x = sg * (ROAD_HALF + 4.f + 9.f * hashf(i, s * 10 + k + 5));
                    float z = zr + SEG * hashf(i, s * 10 + k + 7);
                    mat4 m = translate(v3(x, 0.f, z)) * rotY(hashf(i, s + 40) * 6.28f);
                    drawMesh(p.lit, m);
                    drawMesh(p.glow, m, false);
                }
                // set-back props: houses, rocks, buildings
                float h = hashf(i, s + 20);
                if (city || h < 0.45f) {
                    const prop &p = scen.far_[static_cast<std::size_t>(hashf(i, s + 21) * scen.far_.size()) % scen.far_.size()];
                    float x = sg * (ROAD_HALF + (city ? 16.f : 20.f) + (city ? 6.f : 30.f) * hashf(i, s + 22));
                    float rot = (env->style == sceneryStyle::desert && hashf(i, s + 23) < 0.6f) ? hashf(i, s + 24) * 6.28f : 0.f;
                    mat4 m = translate(v3(x, 0.f, zr + 10.f)) * rotY(rot);
                    drawMesh(p.lit, m);
                    drawMesh(p.glow, m, false);
                }
            }
        }
        // guard rails, shifted so their posts stay put on the road
        float off = -static_cast<float>(std::fmod(pz, 4.0));
        drawMesh(rails, translate(v3(0, 0, off)));
        if (behind > 80.f) drawMesh(rails, translate(v3(0, 0, off - 640.f)));  // the rails' mesh runs -80..560 m
    }

    // a vehicle at (x, zr) facing `heading` (0 = +z, PI = oncoming)
    void drawVehicle(const vmodel &m, float x, float zr, float heading, float yaw, float lean, float wheelA, float steer,
                     bool braking, int indicator, float spin = 0.f, float pitch = 0.f, float wheelie = 0.f) {
        // lean / roll about the long axis, pitch (+ nose down) about the cross axis, and a wheelie
        // (+ front up) about the rear tyre's contact patch
        mat4 base = translate(v3(x, 0.f, zr)) * rotY(heading + yaw + spin) * rotateZ(lean);
        if (wheelie != 0.f && !m.wheels.empty()) {
            float rearZ = m.wheels[0].z;
            for (vec3 w : m.wheels) rearZ = std::min(rearZ, w.z);
            base = base * translate(v3(0.f, 0.f, rearZ)) * rotateX(-wheelie) * translate(v3(0.f, 0.f, -rearZ));
        }
        base = base * rotateX(pitch);
        // shadow
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        drawMesh(shadowQ, translate(v3(x, 0.02f, zr)) * rotY(heading + yaw + spin) * scaleM(v3(m.W + 0.3f, 1.f, m.L + 0.2f)), false);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        drawMesh(m.body, base);
        drawMesh(m.glow, base, false);
        for (std::size_t k = 0; k < m.wheels.size(); k++) {
            vec3 w = m.wheels[k];
            mat4 wm = base * translate(w);
            if (w.z > 0.f && std::fabs(steer) > 1e-3f) wm = wm * rotY(steer);
            wm = wm * rotateX(wheelA);
            drawMesh(m.wheel, wm);
        }
        if (braking) {
            for (vec3 p : {m.tailL, m.tailR}) drawMesh(cubeRed, base * translate(p + v3(0, 0, -0.02f)) * scaleM(v3(0.34f, 0.14f, 0.08f)), false);
        }
        if (indicator != 0 && std::fmod(time, 0.7f) < 0.35f) {
            float sx = indicator > 0 ? 1.f : -1.f;
            vec3 f = indicator > 0 ? m.headR : m.headL, r = indicator > 0 ? m.tailR : m.tailL;
            for (vec3 p : {f, r}) drawMesh(cubeAmber, base * translate(v3(p.x + sx * 0.05f, p.y + 0.12f, p.z)) * scaleM(v3(0.16f, 0.1f, 0.1f)), false);
        }
    }

    // at night: pools of light on the road in front of each vehicle, additive
    void headlightPool(float x, float zr, float heading, float len, float widthScale = 1.f) {
        mesh m;
        const col c = rgb(255, 225, 150);
        const float peak = 75.f;  // alpha in the middle of the beam
        // a trapezoid from just in front of the car, widening, as a grid whose vertex alpha fades to
        // zero at the sides and the far end (and in briefly at the bumper), so the edges are soft
        const int NU = 10, NT = 12;
        auto smooth = [](float e0, float e1, float x) {
            float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        };
        auto vert = [&](int iu, int it) {
            float u = -1.f + 2.f * iu / NU, t = float(it) / NT;
            float hw = (1.0f + 2.8f * t) * widthScale;  // half width: 1.0 m at the bumper, 3.8 m at the far end (times widthScale)
            float a = peak * (1.f - smooth(0.35f, 1.f, std::fabs(u))) * smooth(0.f, 0.08f, t) * (1.f - smooth(0.45f, 1.f, t));
            return vtx{u * hw, 0.03f, t * len, 0, 1, 0, c.r, c.g, c.b, static_cast<unsigned char>(a)};
        };
        for (int it = 0; it < NT; it++)
            for (int iu = 0; iu < NU; iu++) {
                auto a = vert(iu, it), b = vert(iu + 1, it), cc = vert(iu + 1, it + 1), d = vert(iu, it + 1);
                for (const auto &q : {a, b, cc, a, cc, d}) m.v.push_back(q);
            }
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        drawMesh(m, translate(v3(x, 0, zr)) * rotY(heading), false);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }

    void begin3D(const mat4 &proj, const mat4 &view, int w, int h) {
        const environment &e = *env;
        glViewport(0, 0, w, h);
        glUseProgram(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisable(GL_TEXTURE_2D);
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(proj.m.data());
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(view.m.data());
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);
        glClearDepth(1.0);
        glClear(GL_DEPTH_BUFFER_BIT);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glShadeModel(GL_SMOOTH);
        glEnable(GL_NORMALIZE);
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_COLOR_MATERIAL);
        glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
        float pos[4] = {e.sun.x, e.sun.y, e.sun.z, 0.f};
        float dif[4] = {e.diffuse, e.diffuse, e.diffuse * 0.97f, 1.f};
        float amb[4] = {e.ambient, e.ambient, e.ambient * 1.05f, 1.f};
        float zero[4] = {0, 0, 0, 1};
        glLightfv(GL_LIGHT0, GL_POSITION, pos);
        glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
        glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
        glLightfv(GL_LIGHT0, GL_SPECULAR, zero);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, zero);
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_LINEAR);
        glFogf(GL_FOG_START, e.fogStart);
        glFogf(GL_FOG_END, e.fogEnd);
        float fc[4] = {e.skyHorizon.r / 255.f, e.skyHorizon.g / 255.f, e.skyHorizon.b / 255.f, 1.f};
        glFogfv(GL_FOG_COLOR, fc);
    }

    void end3D() {
        glDisable(GL_FOG);
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_COLOR_MATERIAL);
    }

    // the horizon: drawn around the camera, without fog or depth
    void drawHorizon(vec3 eye) {
        glDisable(GL_FOG);
        glDepthMask(GL_FALSE);
        drawMesh(scen.mountains, translate(v3(eye.x, 0, eye.z)), false);
        glDepthMask(GL_TRUE);
        glEnable(GL_FOG);
    }

    // the side camera's see-through window: the scene without the vehicles between the camera and the
    // player is copied aside, those vehicles are drawn, and the copy is laid back over a disc around the
    // player, opaque in the middle and fading out to the edge, so they vanish softly around it
    GLuint cutTex = 0;
    int cutW = 0, cutH = 0;

    void grabScreen(int w, int h) {
        if (!cutTex) glGenTextures(1, &cutTex);
        glBindTexture(GL_TEXTURE_2D, cutTex);
        if (w != cutW || h != cutH) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            cutW = w;
            cutH = h;
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    void fadeCutout(const game &g, const mat4 &proj, const mat4 &view, int w, int h) {
        const vmodel &m = g.pmodel;
        vec3 c = v3(g.px, m.H * 0.5f + std::sin(g.wheelie) * m.L * 0.25f, 0.f);
        float rIn = std::max(m.L, m.H * 2.f) * 0.5f + 0.3f;  // m: fully clear out to here
        float rOut = rIn + 1.6f;                             // m: faded back in by here
        // to pixels: the disc faces the camera, so it stays round on screen
        mat4 pv = proj * view;
        auto toScreen = [&](vec3 p, float &x, float &y) {
            float cx = pv.at(0, 0) * p.x + pv.at(0, 1) * p.y + pv.at(0, 2) * p.z + pv.at(0, 3);
            float cy = pv.at(1, 0) * p.x + pv.at(1, 1) * p.y + pv.at(1, 2) * p.z + pv.at(1, 3);
            float cw = pv.at(3, 0) * p.x + pv.at(3, 1) * p.y + pv.at(3, 2) * p.z + pv.at(3, 3);
            if (cw <= 1e-4f) return false;
            x = (cx / cw * 0.5f + 0.5f) * w;
            y = (cy / cw * 0.5f + 0.5f) * h;
            return true;
        };
        vec3 right = v3(view.at(0, 0), view.at(0, 1), view.at(0, 2));
        float sx, sy, ex, ey;
        if (!toScreen(c, sx, sy) || !toScreen(c + right * rIn, ex, ey)) return;
        float pIn = std::hypot(ex - sx, ey - sy), pOut = pIn * rOut / rIn;

        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0, w, 0, h, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, cutTex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        const int SEG = 64, RINGS = 10;
        auto vert = [&](float r, int k, float alpha) {
            float a = k * 2.f * PI / SEG, x = sx + std::cos(a) * r, y = sy + std::sin(a) * r;
            glColor4f(1.f, 1.f, 1.f, alpha);
            glTexCoord2f(x / w, y / h);
            glVertex2f(x, y);
        };
        glBegin(GL_TRIANGLES);
        for (int k = 0; k < SEG; k++) {  // the clear middle
            glColor4f(1.f, 1.f, 1.f, 1.f);
            glTexCoord2f(sx / w, sy / h);
            glVertex2f(sx, sy);
            vert(pIn, k, 1.f);
            vert(pIn, k + 1, 1.f);
        }
        for (int i = 0; i < RINGS; i++) {  // the fade: smoothstep from clear to untouched
            float t0 = float(i) / RINGS, t1 = float(i + 1) / RINGS;
            float r0 = pIn + (pOut - pIn) * t0, r1 = pIn + (pOut - pIn) * t1;
            float a0 = 1.f - t0 * t0 * (3.f - 2.f * t0), a1 = 1.f - t1 * t1 * (3.f - 2.f * t1);
            for (int k = 0; k < SEG; k++) {
                vert(r0, k, a0); vert(r1, k, a1); vert(r1, k + 1, a1);
                vert(r0, k, a0); vert(r1, k + 1, a1); vert(r0, k + 1, a0);
            }
        }
        glEnd();
        glDisable(GL_BLEND);
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_FOG);
        glEnable(GL_LIGHTING);
        glEnable(GL_DEPTH_TEST);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
    }

    // sparks off the guard rails: short glowing streaks along their motion, white-yellow cooling to
    // orange, added on top (they light up, never darken)
    void drawSparks(const game &g) {
        if (g.sparks.empty()) return;
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        const float trail = 0.06f;  // s of motion (relative to us) a streak shows
        for (int pass = 0; pass < 2; pass++) {
            // a wide dim glow, then the bright core
            glLineWidth(pass == 0 ? 6.f : 2.5f);
            glBegin(GL_LINES);
            for (const game::spark &p : g.sparks) {
                float k = p.age / p.life;  // 0 new .. 1 out
                float a = (1.f - k) * (pass == 0 ? 0.35f : 1.f);
                float zr = static_cast<float>(p.z - g.pz);
                glColor4f(1.f, 0.97f - 0.5f * k, 0.7f - 0.65f * k, a);
                glVertex3f(p.x, p.y, zr);
                glColor4f(1.f, 0.55f - 0.3f * k, 0.1f, 0.f);
                glVertex3f(p.x - p.vx * trail, p.y - p.vy * trail, zr - (p.vz - g.vFwd) * trail);
            }
            glEnd();
        }
        glPointSize(3.f);
        glBegin(GL_POINTS);
        for (const game::spark &p : g.sparks) {
            float k = p.age / p.life;
            glColor4f(1.f, 1.f, 0.85f, 1.f - k);
            glVertex3f(p.x, p.y, static_cast<float>(p.z - g.pz));
        }
        glEnd();
        glPointSize(1.f);
        glLineWidth(1.f);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glEnable(GL_FOG);
        glEnable(GL_LIGHTING);
    }

    // the whole scene for a game state. cutout: vehicles between the camera and the player fade away
    // within a disc around the player (side camera), so the player stays in sight
    void drawGame(const game &g, const mat4 &proj, const mat4 &view, vec3 eye, int w, int h, bool cutout = false) {
        // depth along the view direction, to tell what is between the camera and the player
        vec3 fwd = v3(-view.at(2, 0), -view.at(2, 1), -view.at(2, 2));
        // the world behind the player: a little, or out to the fog when the camera looks back (the hood
        // camera turns with the vehicle)
        behind = fwd.z < 0.6f ? 480.f : 120.f;
        begin3D(proj, view, w, h);
        drawHorizon(eye);
        buildRoad(g.pz, g.mode == gameMode::twoWay);
        drawMesh(dyn, identity());
        drawScenery(g.pz);
        float playerDepth = dot(v3(g.px, 0.f, 0.f) - eye, fwd);
        auto nearer = [&](const trafficCar &t) {
            return cutout && dot(v3(t.x, 0.f, static_cast<float>(t.z - g.pz)) - eye, fwd) < playerDepth - 1.f;
        };
        auto drawCar = [&](const trafficCar &t) {
            float zr = static_cast<float>(t.z - g.pz);
            if (zr < -behind - 10.f || zr > TRAFFIC_DRAW_DIST) return;
            int ind = 0;
            if (t.blink > 0.f || t.toLane != t.lane || std::fabs(t.x - laneX(t.lane)) > 0.2f) {
                int to = t.toLane != t.lane ? t.toLane : t.lane;
                float dx = laneX(to) - t.x;
                if (std::fabs(dx) > 0.2f) ind = (dx > 0 ? 1 : -1) * t.dir;  // in the car's own frame
            }
            float heading = t.dir > 0 ? 0.f : PI;
            float yawT = t.wrecked ? 0.f : std::clamp((laneX(t.lane) - t.x) * 0.04f, -0.08f, 0.08f) * (t.dir > 0 ? 1.f : -1.f);
            drawVehicle(*t.model, t.x, zr, heading, yawT, 0.f, t.wheelA, 0.f, t.brakeLights, ind, t.spin);
            if (env->night && zr < 220.f) headlightPool(t.x, zr + (t.dir > 0 ? t.model->L / 2 : -t.model->L / 2), heading, 22.f);
        };
        bool anyNearer = false;
        for (const trafficCar &t : g.traffic.cars) {
            if (nearer(t)) anyNearer = true;
            else drawCar(t);
        }
        bool braking = g.pv->brake || (g.ph != phase::play && g.ph != phase::countdown);
        drawVehicle(g.pmodel, g.px, 0.f, 0.f, g.yaw, g.lean, g.wheelA, g.steerVis, braking, 0, g.spin, g.pitch, g.wheelie);
        if (env->night && g.pmodel.headlights) headlightPool(g.px, g.pmodel.L / 2, g.yaw, 34.f, 2.f);  // the player's beam: two lanes wide
        drawSparks(g);
        if (anyNearer) {
            grabScreen(w, h);
            for (const trafficCar &t : g.traffic.cars)
                if (nearer(t)) drawCar(t);
            fadeCutout(g, proj, view, w, h);
        }
        end3D();
    }
};

// the chase camera
struct cameraRig {
    int mode = 0;  // 0 chase, 1 far, 2 bumper, 3 side
    static constexpr int MODES = 4;
    vec3 eye{0, 3, -8}, target{0, 1, 10}, up{0, 1, 0};
    float fov = 60.f;
    float smoothX = 0.f;
    int sideSign = 1;  // side camera: +1 on the vehicle's right (+x), -1 its left

    void follow(const game &g, float dt) {
        float v = static_cast<float>(g.pv->kmh());
        bool bike = g.pmodel.bike;
        smoothX += (g.px - smoothX) * std::min(1.f, dt * 5.f);
        float back, up, look;
        this->up = v3(0, 1, 0);
        if (mode == 0) { back = bike ? 5.2f : g.pmodel.L * 0.5f + 5.2f; up = bike ? 2.3f : 2.6f + g.pmodel.H * 0.3f; look = 14.f; }
        else if (mode == 1) { back = g.pmodel.L * 0.5f + 11.f; up = 5.5f; look = 20.f; }
        else { back = -g.pmodel.L * 0.3f; up = bike ? 1.55f : std::max(1.05f, g.pmodel.H * 0.75f); look = 40.f; }
        if (mode == 3) {
            // side: alongside, a little above, looking across at the vehicle. It sits on the side with
            // more road (switching only once you reach an outer lane, so it doesn't flicker) to stay
            // clear of the guard rail, follows lane changes softly and rises with a wheelie
            // it turns with the vehicle (not with a crash's spin), keeping to the vehicle's side; it
            // swaps sides when its own would put it out past the rail and the other wouldn't
            float off = bike ? 5.0f : g.pmodel.L * 0.5f + 3.4f;
            float h = g.yaw, fx = std::sin(h), fz = std::cos(h), rx = std::cos(h), rz = -std::sin(h);
            float mineX = g.px + sideSign * off * rx, otherX = g.px - sideSign * off * rx;
            if (std::fabs(mineX) > ROAD_HALF - 1.f && std::fabs(otherX) < std::fabs(mineX)) sideSign = -sideSign;
            float lift = std::sin(g.wheelie) * 0.7f;
            eye = v3(smoothX + sideSign * off * rx, (bike ? 1.15f : 1.0f + g.pmodel.H * 0.3f) + lift * 0.5f, sideSign * off * rz);
            // aimed a little ahead of the vehicle, so it sits behind centre with room to see what is
            // coming on either side (from its right it travels rightward on screen, from its left leftward)
            float ahead = bike ? 0.7f : 1.0f;
            target = v3(g.px + fx * ahead, (bike ? 0.85f : g.pmodel.H * 0.45f) + lift, fz * ahead);
            if (g.shake > 0.f) {
                float s = g.shake * 0.25f;
                eye = eye + v3(0.f, s * std::sin(g.crashT * 43.f + 1.f), s * std::sin(g.st.time * 61.f + g.crashT * 50.f));
            }
            fov += (50.f - fov) * std::min(1.f, dt * 4.f);
            return;
        }
        if (mode == 2) {
            // hood: on the vehicle, facing where it faces (all the way round)
            float h = g.yaw + g.spin, sh = std::sin(h), ch = std::cos(h);
            vec3 fwd = v3(sh, 0.f, ch);
            // a bike's rider leans with it: the view rolls about the tyres' contact with the road
            float l = bike ? g.lean : 0.f;
            this->up = v3(-std::sin(l) * ch, std::cos(l), std::sin(l) * sh);
            eye = v3(g.px, 0.f, 0.f) + fwd * (-back) + this->up * up;
            target = eye + fwd * look - this->up * 0.2f;
        } else {
            eye = v3(smoothX * 0.85f + g.px * 0.15f, up, -back);
            target = v3(g.px * 0.9f, 1.0f, look);
        }
        if (g.shake > 0.f) {
            float s = g.shake * 0.35f;
            eye = eye + v3(s * std::sin(g.st.time * 61.f + g.crashT * 50.f), s * std::sin(g.crashT * 43.f + 1.f), 0.f);
        }
        // a slight rumble at speed
        float r = std::clamp((v - 120.f) / 200.f, 0.f, 1.f) * 0.03f;
        eye.y += r * std::sin(static_cast<float>(g.pz) * 1.7f);
        float fovGoal = 58.f + std::clamp(v, 0.f, 300.f) * 0.055f;
        fov += (fovGoal - fov) * std::min(1.f, dt * 2.f);
    }
};

}  // namespace tr
