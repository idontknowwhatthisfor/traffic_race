// Unit tests for game/rigid.hpp: contact detection and the impulse response.
// make -f eng_game.mk test-rigid
#include "../game/rigid.hpp"

#include <cstdio>
#include <cmath>

using namespace tr::rigid;

static int fails = 0, checks = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        checks++;                                                          \
        if (!(cond)) {                                                     \
            fails++;                                                       \
            std::printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond);   \
            std::printf(__VA_ARGS__);                                      \
            std::printf("\n");                                             \
        }                                                                  \
    } while (0)

static const float PI = 3.14159265f;

static body car(float x, float z, float h, float vx, float vz, float m = 1400.f, float hl = 2.25f, float hw = 0.9f) {
    body b;
    b.x = x; b.z = z; b.h = h; b.vx = vx; b.vz = vz;
    b.m = m; b.hl = hl; b.hw = hw; b.I = boxInertia(m, hl, hw);
    return b;
}
static float px(const body &b) { return b.m * b.vx; }
static float pz(const body &b) { return b.m * b.vz; }
static float angMom(const body &b) { return b.m * cross(b.x, b.z, b.vx, b.vz) + b.I * b.w; }
static float energy(const body &b) { return 0.5f * b.m * (b.vx * b.vx + b.vz * b.vz) + 0.5f * b.I * b.w * b.w; }

// the conservation laws for one resolved contact
static void conserves(const char *name, body a, body b, float e, float mu) {
    contact c = collide(a, b);
    CHECK(c.hit, "%s: should touch", name);
    float p0x = px(a) + px(b), p0z = pz(a) + pz(b);
    // angular momentum about the contact point (the positional push moves the centres, not momentum)
    auto L = [&](const body &q) { return q.m * cross(q.x - c.px, q.z - c.pz, q.vx, q.vz) + q.I * q.w; };
    float L0 = L(a) + L(b), E0 = energy(a) + energy(b);
    float pre = closingSpeed(a, b, c);
    body a1 = a, b1 = b;
    impulse r = resolve(a1, b1, c, e, mu, 1e9f);  // slop huge: no positional push, so L about the point is exact
    float scale = std::max(1.f, std::fabs(p0x) + std::fabs(p0z));
    CHECK(std::fabs(px(a1) + px(b1) - p0x) < 1e-3f * scale, "%s: x momentum %g -> %g", name, p0x, px(a1) + px(b1));
    CHECK(std::fabs(pz(a1) + pz(b1) - p0z) < 1e-3f * scale, "%s: z momentum %g -> %g", name, p0z, pz(a1) + pz(b1));
    float L1 = L(a1) + L(b1);
    CHECK(std::fabs(L1 - L0) < 1e-3f * std::max(1.f, std::fabs(L0) + scale), "%s: angular momentum %g -> %g", name, L0, L1);
    float E1 = energy(a1) + energy(b1);
    CHECK(E1 <= E0 * (1.f + 1e-4f) + 1e-3f, "%s: energy grew %g -> %g", name, E0, E1);
    CHECK(r.closing > 0.f && r.jn > 0.f, "%s: closing %g jn %g", name, r.closing, r.jn);
    CHECK(std::fabs(pre - r.closing) < 1e-4f, "%s: closingSpeed %g vs resolve's %g", name, pre, r.closing);
    // afterwards the contact points do not close any more
    float rax = c.px - a1.x, raz = c.pz - a1.z, rbx = c.px - b1.x, rbz = c.pz - b1.z;
    float ux = (b1.vx + b1.w * rbz) - (a1.vx + a1.w * raz), uz = (b1.vz - b1.w * rbx) - (a1.vz - a1.w * rax);
    CHECK(ux * c.nx + uz * c.nz >= -1e-3f, "%s: still closing at %g", name, ux * c.nx + uz * c.nz);
}

int main() {
    // ---- contact detection ----
    {
        // apart along the road, and side by side with a gap
        CHECK(!collide(car(0, 0, 0, 0, 0), car(0, 5, 0, 0, 0)).hit, "5 m apart along");
        CHECK(!collide(car(0, 0, 0, 0, 0), car(2, 0, 0, 0, 0)).hit, "2 m apart across");
        // rear-end: b just ahead overlapping 0.3 m
        contact c = collide(car(0, 0, 0, 0, 0), car(0, 4.2f, 0, 0, 0));
        CHECK(c.hit && std::fabs(c.depth - 0.3f) < 1e-4f, "rear-end depth %g", c.depth);
        CHECK(std::fabs(c.nz - 1.f) < 1e-5f && std::fabs(c.nx) < 1e-5f, "rear-end normal (%g, %g)", c.nx, c.nz);
        CHECK(std::fabs(c.px) < 1e-4f && std::fabs(c.pz - 2.1f) < 1e-4f, "rear-end point (%g, %g)", c.px, c.pz);
        // side by side, b to the left (-x)
        c = collide(car(0, 0, 0, 0, 0), car(-1.7f, 0.5f, 0, 0, 0));
        CHECK(c.hit && std::fabs(c.nx + 1.f) < 1e-5f && std::fabs(c.depth - 0.1f) < 1e-4f, "side normal (%g,%g) depth %g", c.nx, c.nz, c.depth);
        // offset rear-end: the overlap's middle, between the two overlapping corners
        c = collide(car(0, 0, 0, 0, 0), car(1.f, 4.2f, 0, 0, 0));
        CHECK(c.hit && std::fabs(c.px - 0.5f) < 1e-3f && std::fabs(c.pz - 2.1f) < 1e-3f, "offset point (%g, %g)", c.px, c.pz);
        // a rotated box: the front corner of a car turned 45 degrees (at x 0.95, z 2.23) poking 0.28 m
        // into the rear face of one ahead
        c = collide(car(0, 0, PI / 4, 0, 0), car(0.9f, 4.2f, 0, 0, 0));
        CHECK(c.hit, "rotated: should touch");
        CHECK(c.nz > 0.99f && std::fabs(c.depth - 0.277f) < 0.01f, "rotated normal (%g, %g) depth %g", c.nx, c.nz, c.depth);
        CHECK(std::fabs(c.px - 0.95f) < 0.1f && std::fabs(c.pz - 2.1f) < 0.15f, "rotated point (%g, %g)", c.px, c.pz);
        // the normal points from a to b whichever way round they are
        contact c2 = collide(car(0, 4.2f, 0, 0, 0), car(0, 0, 0, 0, 0));
        CHECK(std::fabs(c2.nz + 1.f) < 1e-5f, "reversed normal %g", c2.nz);
        // a heading of PI (oncoming) is the same box
        CHECK(collide(car(0, 0, 0, 0, 0), car(0, 4.2f, PI, 0, 0)).hit, "oncoming box");
    }
    // ---- the response ----
    {
        // head-on, equal masses, fully plastic (e = 0): both stop
        body a = car(0, 0, 0, 0, 20), b = car(0, 4.4f, PI, 0, -20);
        resolve(a, b, collide(a, b), 0.f, 0.5f);
        CHECK(std::fabs(a.vz) < 1e-3f && std::fabs(b.vz) < 1e-3f, "plastic head-on: %g %g", a.vz, b.vz);
        CHECK(std::fabs(a.w) < 1e-5f && std::fabs(b.w) < 1e-5f, "centred head-on spins %g %g", a.w, b.w);
        // elastic (e = 1), equal masses: they swap speeds
        a = car(0, 0, 0, 0, 30); b = car(0, 4.4f, 0, 0, 10);
        resolve(a, b, collide(a, b), 1.f, 0.f);
        CHECK(std::fabs(a.vz - 10.f) < 1e-3f && std::fabs(b.vz - 30.f) < 1e-3f, "elastic swap: %g %g", a.vz, b.vz);
        // a car into a heavy truck: the car bounces back, the truck barely moves
        a = car(0, 0, 0, 0, 30); b = car(0, 6.4f, 0, 0, 0, 15000.f, 4.2f, 1.25f);
        resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(a.vz < 0.f && b.vz > 0.f && b.vz < 4.f, "car into truck: car %g truck %g", a.vz, b.vz);
        // the reverse: a truck into a car sends the car off faster than the truck was going
        a = car(0, 0, 0, 0, 25, 15000.f, 4.2f, 1.25f); b = car(0, 6.4f, 0, 0, 0);
        resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(b.vz > 25.f && a.vz < 25.f && a.vz > 22.f, "truck into car: truck %g car %g", a.vz, b.vz);
        // separating already: no impulse (only the positional push)
        a = car(0, 0, 0, 0, 10); b = car(0, 4.4f, 0, 0, 20);
        impulse r = resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(r.jn == 0.f && a.vz == 10.f && b.vz == 20.f, "separating: jn %g", r.jn);
        CHECK(b.z - a.z > 4.4f, "separating still pushed apart: %g", b.z - a.z);
        // an off-centre rear-end, the struck car off to +x: pushed forward at its -x rear corner it turns
        // its nose toward +x (h rises); the striker, pushed back at its +x front corner, turns that way
        // too. Mirrored (struck car off to -x) both turn the other way
        a = car(0, 0, 0, 0, 30); b = car(1.2f, 4.4f, 0, 0, 15);
        resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(b.w > 0.05f, "offset rear-end: struck car spins %g (want > 0)", b.w);
        CHECK(a.w > 0.05f, "offset rear-end: striker spins %g (want > 0)", a.w);
        a = car(0, 0, 0, 0, 30); b = car(-1.2f, 4.4f, 0, 0, 15);
        resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(b.w < -0.05f && a.w < -0.05f, "mirrored: %g %g (want < 0)", b.w, a.w);
        // a side swipe: friction drags the faster one back and the slower one forward, and they part sideways
        a = car(0, 0, 0, 1, 40); b = car(1.75f, 1.f, 0, -1, 25);
        r = resolve(a, b, collide(a, b), 0.2f, 0.5f);
        CHECK(a.vz < 40.f && b.vz > 25.f, "swipe friction: %g %g", a.vz, b.vz);
        CHECK(a.vx < 0.f && b.vx > 0.f, "swipe parts them: %g %g", a.vx, b.vx);
        CHECK(r.jt > 0.f && r.jt <= 0.5f * r.jn + 1e-3f, "Coulomb: jt %g jn %g", r.jt, r.jn);
        // the positional push takes them out of each other (the lighter one more)
        a = car(0, 0, 0, 0, 0, 1000.f); b = car(0, 4.f, 0, 0, 0, 3000.f);
        resolve(a, b, collide(a, b), 0.f, 0.f, 0.f, 1.f);
        CHECK(std::fabs((b.z - a.z) - 4.5f) < 1e-3f, "pushed out to touching: gap %g", b.z - a.z);
        CHECK(std::fabs(a.z) > std::fabs(b.z - 4.f) * 2.9f, "lighter moves more: %g vs %g", a.z, b.z - 4.f);
    }
    // ---- conservation over a spread of contacts ----
    {
        conserves("head-on", car(0, 0, 0, 0, 30), car(0.3f, 4.4f, PI, 0, -25), 0.2f, 0.6f);
        conserves("rear-end offset", car(0, 0, 0, 0, 40), car(1.1f, 4.3f, 0, 0, 20), 0.3f, 0.6f);
        conserves("t-bone", car(0, 0, PI / 2, 15, 0), car(3.f, 0.5f, 0, 0, 20), 0.2f, 0.6f);
        conserves("angled spinning", [] { body b = car(0, 0, 0.4f, 3, 35); b.w = 1.5f; return b; }(), car(1.4f, 4.f, -0.2f, 0, 22), 0.4f, 0.8f);
        conserves("bike into bus", car(0, 0, 0, 0, 45, 250.f, 1.f, 0.4f), car(0.5f, 6.9f, 0, 0, 18, 12000.f, 6.f, 1.25f), 0.2f, 0.6f);
        conserves("swipe", car(0, 0, 0, 1.5f, 45), car(1.75f, 0.8f, 0, -0.5f, 25), 0.2f, 0.6f);
        conserves("elastic frictionless", car(0, 0, 0.3f, 2, 30), car(1.f, 4.2f, 0, 0, 0), 1.f, 0.f);
    }
    std::printf("%d/%d checks passed\n", checks - fails, checks);
    std::printf("%s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
