// low-poly mesh building and fixed-function OpenGL drawing. Everything is in metres, y up, the
// vehicles face +z. Meshes carry a colour per vertex and flat (per-face) normals, which gives the
// faceted "low-poly" look without textures.
#pragma once

namespace tr {

struct col {
    unsigned char r = 255, g = 255, b = 255, a = 255;
};
inline col rgb(int r, int g, int b, int a = 255) {
    return {static_cast<unsigned char>(r), static_cast<unsigned char>(g), static_cast<unsigned char>(b), static_cast<unsigned char>(a)};
}
inline col shade(col c, float f) {
    auto s = [f](unsigned char v) { return static_cast<unsigned char>(std::clamp(v * f, 0.f, 255.f)); };
    return {s(c.r), s(c.g), s(c.b), c.a};
}
inline col mixc(col a, col b, float t) {
    auto m = [t](unsigned char x, unsigned char y) { return static_cast<unsigned char>(x + (y - x) * t); };
    return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b), m(a.a, b.a)};
}

struct vtx {
    float px, py, pz, nx, ny, nz;
    unsigned char r, g, b, a;
};

inline mat4 rotY(float a) {
    mat4 r = identity();
    float c = std::cos(a), s = std::sin(a);
    r.at(0, 0) = c; r.at(0, 2) = s;
    r.at(2, 0) = -s; r.at(2, 2) = c;
    return r;
}
inline mat4 scaleM(vec3 s) {
    mat4 r = identity();
    r.at(0, 0) = s.x; r.at(1, 1) = s.y; r.at(2, 2) = s.z;
    return r;
}
inline mat4 lookAt(vec3 eye, vec3 target, vec3 up) {
    vec3 f = normalize(target - eye), s = normalize(cross(f, up)), u = cross(s, f);
    mat4 r = identity();
    r.at(0, 0) = s.x; r.at(0, 1) = s.y; r.at(0, 2) = s.z;
    r.at(1, 0) = u.x; r.at(1, 1) = u.y; r.at(1, 2) = u.z;
    r.at(2, 0) = -f.x; r.at(2, 1) = -f.y; r.at(2, 2) = -f.z;
    r.at(0, 3) = -dot(s, eye); r.at(1, 3) = -dot(u, eye); r.at(2, 3) = dot(f, eye);
    return r;
}
inline vec3 v3(float x, float y, float z) { return {x, y, z}; }

struct mesh {
    std::vector<vtx> v;

    // one triangle; its normal is turned to face away from `inside` (a point inside the solid), so the
    // winding of the corners never matters
    void tri(vec3 a, vec3 b, vec3 c, col k, vec3 inside) {
        vec3 n = cross(b - a, c - a);
        float len = length(n);
        if (len < 1e-9f) return;
        n = n * (1.f / len);
        vec3 mid = (a + b + c) * (1.f / 3.f);
        if (dot(n, mid - inside) < 0.f) n = n * -1.f;
        for (vec3 p : {a, b, c}) v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, k.r, k.g, k.b, k.a});
    }
    void quad(vec3 a, vec3 b, vec3 c, vec3 d, col k, vec3 inside) {
        tri(a, b, c, k, inside);
        tri(a, c, d, k, inside);
    }
    // a hexahedron: p[0..3] the bottom ring, p[4..7] the top ring, both in the same order around
    void hexa(const std::array<vec3, 8> &p, col k, float topShade = 1.f) {
        vec3 c{0, 0, 0};
        for (const vec3 &q : p) c = c + q;
        c = c * 0.125f;
        quad(p[0], p[1], p[2], p[3], shade(k, 0.8f), c);
        quad(p[4], p[5], p[6], p[7], shade(k, topShade), c);
        for (int i = 0; i < 4; i++) {
            int j = (i + 1) % 4;
            quad(p[i], p[j], p[j + 4], p[i + 4], k, c);
        }
    }
    void box(vec3 lo, vec3 hi, col k) {
        hexa({v3(lo.x, lo.y, lo.z), v3(hi.x, lo.y, lo.z), v3(hi.x, lo.y, hi.z), v3(lo.x, lo.y, hi.z),
              v3(lo.x, hi.y, lo.z), v3(hi.x, hi.y, lo.z), v3(hi.x, hi.y, hi.z), v3(lo.x, hi.y, hi.z)}, k);
    }
    // a box centred on x = 0 from z0 to z1 whose bottom (y0, half width wb) and top (y1, half width wt,
    // z from zt0 to zt1) differ: windscreens, bonnets, cabs
    void slab(float wb, float wt, float y0, float y1, float z0, float z1, float zt0, float zt1, col k, float cx = 0.f) {
        hexa({v3(cx - wb, y0, z0), v3(cx + wb, y0, z0), v3(cx + wb, y0, z1), v3(cx - wb, y0, z1),
              v3(cx - wt, y1, zt0), v3(cx + wt, y1, zt0), v3(cx + wt, y1, zt1), v3(cx - wt, y1, zt1)}, k);
    }
    // a cylinder along x (wheels): centre, radius, width
    void cylX(vec3 c, float r, float w, col k, int seg = 12, col capCol = {0, 0, 0, 0}) {
        if (capCol.a == 0) capCol = k;
        float x0 = c.x - w / 2, x1 = c.x + w / 2;
        for (int i = 0; i < seg; i++) {
            float a0 = 2.f * PI * i / seg, a1 = 2.f * PI * (i + 1) / seg;
            vec3 p0{0, c.y + r * std::cos(a0), c.z + r * std::sin(a0)}, p1{0, c.y + r * std::cos(a1), c.z + r * std::sin(a1)};
            quad(v3(x0, p0.y, p0.z), v3(x1, p0.y, p0.z), v3(x1, p1.y, p1.z), v3(x0, p1.y, p1.z), k, c);
            tri(v3(x0, c.y, c.z), v3(x0, p0.y, p0.z), v3(x0, p1.y, p1.z), capCol, c);
            tri(v3(x1, c.y, c.z), v3(x1, p0.y, p0.z), v3(x1, p1.y, p1.z), capCol, c);
        }
    }
    // a vertical cylinder or cone (r1 = 0): trunks, posts, pine layers
    void cylY(vec3 base, float r0, float r1, float h, col k, int seg = 8) {
        vec3 c = base + v3(0, h * 0.4f, 0);
        for (int i = 0; i < seg; i++) {
            float a0 = 2.f * PI * i / seg, a1 = 2.f * PI * (i + 1) / seg;
            vec3 b0 = base + v3(r0 * std::cos(a0), 0, r0 * std::sin(a0)), b1 = base + v3(r0 * std::cos(a1), 0, r0 * std::sin(a1));
            vec3 t0 = base + v3(r1 * std::cos(a0), h, r1 * std::sin(a0)), t1 = base + v3(r1 * std::cos(a1), h, r1 * std::sin(a1));
            if (r1 > 1e-4f) quad(b0, b1, t1, t0, k, c);
            else tri(b0, b1, t0, k, c);
            if (r1 > 1e-4f) tri(base + v3(0, h, 0), t0, t1, shade(k, 1.05f), c);
        }
    }
    // a low-poly ellipsoid (helmets, heads, rocks)
    void blob(vec3 c, vec3 r, col k, int rings = 5, int seg = 8) {
        auto P = [&](int i, int j) {
            float th = PI * i / rings, ph = 2.f * PI * j / seg;
            return c + v3(r.x * std::sin(th) * std::cos(ph), r.y * std::cos(th), r.z * std::sin(th) * std::sin(ph));
        };
        for (int i = 0; i < rings; i++)
            for (int j = 0; j < seg; j++) {
                vec3 a = P(i, j), b = P(i + 1, j), cc = P(i + 1, j + 1), d = P(i, j + 1);
                if (i == 0) tri(a, b, cc, k, c);
                else if (i == rings - 1) tri(a, b, d, k, c);
                else quad(a, b, cc, d, k, c);
            }
    }
    // a flat quad facing up (road markings, shadows, ground)
    void flat(float x0, float x1, float z0, float z1, float y, col k) {
        vec3 n{0, 1, 0};
        vec3 p[6] = {v3(x0, y, z0), v3(x1, y, z0), v3(x1, y, z1), v3(x0, y, z0), v3(x1, y, z1), v3(x0, y, z1)};
        for (vec3 q : p) v.push_back({q.x, q.y, q.z, n.x, n.y, n.z, k.r, k.g, k.b, k.a});
    }
    void append(const mesh &o, const mat4 &m) {
        for (vtx q : o.v) {
            vec3 p = transformPoint(m, {q.px, q.py, q.pz});
            vec3 n = transformPoint(m, {q.nx, q.ny, q.nz}) - transformPoint(m, {0, 0, 0});
            float l = length(n);
            if (l > 1e-6f) n = n * (1.f / l);
            v.push_back({p.x, p.y, p.z, n.x, n.y, n.z, q.r, q.g, q.b, q.a});
        }
    }
    void clear() { v.clear(); }
    bool empty() const { return v.empty(); }
};

// draws a mesh under a model matrix. lit = false for things that glow (lamps, lit windows, lights)
inline void drawMesh(const mesh &m, const mat4 &model, bool lit = true) {
    if (m.v.empty()) return;
    glPushMatrix();
    glMultMatrixf(model.m.data());
    if (!lit) glDisable(GL_LIGHTING);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(vtx), &m.v[0].px);
    glNormalPointer(GL_FLOAT, sizeof(vtx), &m.v[0].nx);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(vtx), &m.v[0].r);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m.v.size()));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    if (!lit) glEnable(GL_LIGHTING);
    glPopMatrix();
}

}  // namespace tr
