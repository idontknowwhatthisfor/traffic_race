#pragma once
// Simple 2D rigid-body collisions between vehicles, as boxes on the road plane (no dependencies, so
// tests/rigid_test.cpp can check it on its own).
//
// Axes as the game has them: x across the road, z along it. A heading h points the body's nose at
// (sin h, cos h); its rate w = dh/dt turns a point at r = (rx, rz) from the centre at w * (rz, -rx).
// So the "cross product" that goes with it is cross(r, f) = rz * fx - rx * fz, and the angular
// momentum about the origin is m * cross(pos, vel) + I * w.
#include <algorithm>
#include <cmath>

namespace tr::rigid {

struct body {
    float x = 0.f, z = 0.f, h = 0.f;    // centre, heading
    float vx = 0.f, vz = 0.f, w = 0.f;  // velocity of the centre, heading rate
    float m = 1.f, I = 1.f;             // kg, kg m^2 about the vertical
    float hl = 1.f, hw = 1.f;           // half length (along the nose), half width
};

// a uniform box's moment of inertia about its vertical axis
inline float boxInertia(float m, float hl, float hw) { return m * (hl * hl + hw * hw) / 3.f; }

inline float cross(float rx, float rz, float fx, float fz) { return rz * fx - rx * fz; }

struct contact {
    bool hit = false;
    float nx = 0.f, nz = 0.f;  // unit normal, from a toward b
    float depth = 0.f;         // how far they overlap along it (the least push that parts them)
    float px = 0.f, pz = 0.f;  // the contact point (the middle of the overlap's corners)
};

// separating axes: each box's forward and side. The least overlap gives the normal; the contact
// point is the average of the corners of either box that lie inside the other
inline contact collide(const body &a, const body &b) {
    contact c;
    float dx = b.x - a.x, dz = b.z - a.z;
    float least = 1e30f;
    const body *bs[2] = {&a, &b};
    auto radius = [](const body &q, float ax, float az) {
        float fx = std::sin(q.h), fz = std::cos(q.h);
        return q.hl * std::fabs(fx * ax + fz * az) + q.hw * std::fabs(fz * ax - fx * az);
    };
    for (const body *o : bs)
        for (int k = 0; k < 2; k++) {
            // the forward (k = 0) or the side (k = 1, toward +x when h = 0)
            float ax = k == 0 ? std::sin(o->h) : std::cos(o->h), az = k == 0 ? std::cos(o->h) : -std::sin(o->h);
            float d = dx * ax + dz * az;
            float pen = radius(a, ax, az) + radius(b, ax, az) - std::fabs(d);
            if (pen < 0.f) return c;  // a gap along this axis: apart
            if (pen < least) {
                least = pen;
                float s = d >= 0.f ? 1.f : -1.f;
                c.nx = ax * s;
                c.nz = az * s;
            }
        }
    c.hit = true;
    c.depth = least;
    // the corners inside the other box (with a little give, so flush faces count)
    float sx = 0.f, sz = 0.f;
    int n = 0;
    for (int which = 0; which < 2; which++) {
        const body &p = *bs[which], &q = *bs[1 - which];
        float fx = std::sin(p.h), fz = std::cos(p.h), rx = std::cos(p.h), rz = -std::sin(p.h);
        float qfx = std::sin(q.h), qfz = std::cos(q.h), qrx = std::cos(q.h), qrz = -std::sin(q.h);
        for (int i = 0; i < 4; i++) {
            float l = (i & 1) ? p.hl : -p.hl, s = (i & 2) ? p.hw : -p.hw;
            float cx = p.x + fx * l + rx * s, cz = p.z + fz * l + rz * s;
            float ox = cx - q.x, oz = cz - q.z;
            const float give = 0.02f;
            if (std::fabs(ox * qfx + oz * qfz) <= q.hl + give && std::fabs(ox * qrx + oz * qrz) <= q.hw + give) {
                sx += cx;
                sz += cz;
                n++;
            }
        }
    }
    if (n > 0) {
        c.px = sx / n;
        c.pz = sz / n;
    } else {
        // edges crossing with no corner inside (a deep cross): the middle of the overlap along the normal
        float ra = radius(a, c.nx, c.nz);
        c.px = a.x + c.nx * (ra - least / 2);
        c.pz = a.z + c.nz * (ra - least / 2);
    }
    return c;
}

// how fast the contact points close along the normal (> 0: closing)
inline float closingSpeed(const body &a, const body &b, const contact &c) {
    float rax = c.px - a.x, raz = c.pz - a.z, rbx = c.px - b.x, rbz = c.pz - b.z;
    float ux = (b.vx + b.w * rbz) - (a.vx + a.w * raz), uz = (b.vz - b.w * rbx) - (a.vz - a.w * rax);
    return -(ux * c.nx + uz * c.nz);
}

struct impulse {
    float jn = 0.f, jt = 0.f;  // N s along the normal and the tangent (on b; a gets the opposite)
    float closing = 0.f;       // m/s the contact points were closing at along the normal (> 0: closing)
};

// One impulse at the contact: the normal one with restitution e, then Coulomb friction (mu) along
// the sliding direction, then the overlap pushed out in proportion to the inverse masses
inline impulse resolve(body &a, body &b, const contact &c, float e, float mu, float slop = 0.01f, float push = 0.8f) {
    impulse r;
    if (!c.hit) return r;
    float ima = 1.f / a.m, imb = 1.f / b.m, iia = 1.f / a.I, iib = 1.f / b.I;
    float rax = c.px - a.x, raz = c.pz - a.z, rbx = c.px - b.x, rbz = c.pz - b.z;
    auto relVel = [&](float &ux, float &uz) {
        ux = (b.vx + b.w * rbz) - (a.vx + a.w * raz);
        uz = (b.vz - b.w * rbx) - (a.vz - a.w * rax);
    };
    auto apply = [&](float jx, float jz) {
        a.vx -= jx * ima; a.vz -= jz * ima; a.w -= cross(rax, raz, jx, jz) * iia;
        b.vx += jx * imb; b.vz += jz * imb; b.w += cross(rbx, rbz, jx, jz) * iib;
    };
    auto effMass = [&](float ux, float uz) {
        float ca = cross(rax, raz, ux, uz), cb = cross(rbx, rbz, ux, uz);
        return ima + imb + ca * ca * iia + cb * cb * iib;
    };
    float ux, uz;
    relVel(ux, uz);
    float vn = ux * c.nx + uz * c.nz;
    r.closing = -vn;
    if (vn < 0.f) {
        r.jn = -(1.f + e) * vn / effMass(c.nx, c.nz);
        apply(r.jn * c.nx, r.jn * c.nz);
        // friction against the sliding left at the contact, up to mu times the normal impulse
        relVel(ux, uz);
        vn = ux * c.nx + uz * c.nz;
        float tx = ux - vn * c.nx, tz = uz - vn * c.nz;
        float vt = std::sqrt(tx * tx + tz * tz);
        if (vt > 1e-5f) {
            tx /= vt;
            tz /= vt;
            float jt = std::min(vt / effMass(tx, tz), mu * r.jn);
            r.jt = jt;
            apply(-jt * tx, -jt * tz);  // against b's sliding relative to a
        }
    }
    // the overlap: pushed apart, the lighter one moving more
    float corr = std::max(c.depth - slop, 0.f) * push / (ima + imb);
    a.x -= c.nx * corr * ima; a.z -= c.nz * corr * ima;
    b.x += c.nx * corr * imb; b.z += c.nz * corr * imb;
    return r;
}

}  // namespace tr::rigid
