#!/usr/bin/env python3
"""
High-Detail Parametric 3D CAD + UV Mesh Generator for NOVA WING v1.1.0.
Generates 13 sculpted, UV-mapped sci-fi & nature 3D meshes with mathematically verified
outward winding, smooth normals, and procedural surface texture assignments into
main/meshes.h and main/meshes.c.

Coordinate convention (matching engine3d.c):
  +X = Right, +Y = Up, +Z = Forward (ship nose points +Z; camera looks down +Z)
  Front-facing outward normal: N = (v1 - v0) x (v2 - v0)
"""

import math
import os

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
MAIN_DIR = os.path.join(os.path.dirname(SCRIPT_DIR), "main")

MAT_SKY, MAT_WHITE, MAT_BLUE, MAT_RED = 0, 1, 2, 3
MAT_TERRAIN, MAT_STEEL, MAT_GOLD, MAT_GREEN = 4, 5, 6, 7
MAT_FIRE, MAT_CYAN, MAT_PURPLE, MAT_GROUND = 8, 9, 10, 11
MAT_ROCK, MAT_ORANGE, MAT_HUD, MAT_GLOW = 12, 13, 14, 15

TEX_NONE         = 0
TEX_HULL_WHITE   = 1   # TEX_NOVAX_HULL
TEX_HULL_BLUE    = 2   # TEX_NOVAX_WING
TEX_CANOPY       = 3   # TEX_CANOPY
TEX_ARMOR        = 4   # TEX_FRIGATE
TEX_BOSS_DREAD   = 5   # TEX_BOSS_DREAD
TEX_CLIFF        = 6   # TEX_CLIFF_ALPINE
TEX_FOREST       = 7   # TEX_FOREST_SLOPE
TEX_ASTEROID     = 8   # TEX_ASTEROID
TEX_ARCH         = 9   # TEX_ARCH_TECH
TEX_GOLD_TECH    = 10  # TEX_GOLD_RING
TEX_TRENCH       = 11  # TEX_TRENCH_WALL
TEX_VIPER        = 12  # TEX_VIPER
TEX_VOLCANIC     = 13  # TEX_VOLCANIC
TEX_BOSS_CORE    = 14  # TEX_BOSS_CORE

E3D_FLAT     = 0x00
E3D_GOURAUD  = 0x01
E3D_UNLIT    = 0x02
E3D_TWOSIDED = 0x04


def vsub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def vcross(a, b):
    return (a[1]*b[2] - a[2]*b[1], a[2]*b[0] - a[0]*b[2], a[0]*b[1] - a[1]*b[0])
def vdot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def vnorm(a):
    l = math.sqrt(a[0]*a[0] + a[1]*a[1] + a[2]*a[2])
    return (0.0, 1.0, 0.0) if l < 1e-8 else (a[0]/l, a[1]/l, a[2]/l)


class MeshBuilder:
    def __init__(self, name):
        self.name = name
        self.verts = []  # (x, y, z, u, v) with u,v in 0..255
        self.tris = []   # (v0, v1, v2, mat, tex, flags)

    def add_v(self, x, y, z, u=128, v=128):
        idx = len(self.verts)
        ui = max(0, min(255, int(round(u))))
        vi = max(0, min(255, int(round(v))))
        self.verts.append((float(x), float(y), float(z), ui, vi))
        return idx

    def _xyz(self, idx):
        p = self.verts[idx]
        return (p[0], p[1], p[2])

    def add_tri(self, i0, i1, i2, mat, tex=TEX_NONE, flags=E3D_FLAT, ref_center=None):
        p0, p1, p2 = self._xyz(i0), self._xyz(i1), self._xyz(i2)
        n = vcross(vsub(p1, p0), vsub(p2, p0))
        if ref_center is not None:
            c = ((p0[0]+p1[0]+p2[0])/3.0, (p0[1]+p1[1]+p2[1])/3.0, (p0[2]+p1[2]+p2[2])/3.0)
            out = vsub(c, ref_center)
            if vdot(n, out) < 0:
                i1, i2 = i2, i1
        self.tris.append((i0, i1, i2, mat, tex, flags))

    def add_quad(self, i0, i1, i2, i3, mat, tex=TEX_NONE, flags=E3D_FLAT, ref_center=None):
        self.add_tri(i0, i1, i2, mat, tex, flags, ref_center)
        self.add_tri(i0, i2, i3, mat, tex, flags, ref_center)

    def add_uv_quad(self, p0, p1, p2, p3, mat, tex=TEX_NONE, flags=E3D_FLAT, ref_center=None,
                    u0=0, v0=0, u1=255, v1=255):
        """Add a dedicated UV-mapped quad with crisp 0..255 panel coordinates."""
        a = self.add_v(*p0, u0, v0)
        b = self.add_v(*p1, u1, v0)
        c = self.add_v(*p2, u1, v1)
        d = self.add_v(*p3, u0, v1)
        self.add_quad(a, b, c, d, mat, tex, flags, ref_center)

    def add_box(self, cx, cy, cz, hx, hy, hz, mat, tex=TEX_NONE, flags=E3D_FLAT,
                top_mat=None, front_mat=None, back_mat=None,
                top_tex=None, front_tex=None, back_tex=None):
        """Axis-aligned box with guaranteed outward winding and crisp face UVs."""
        c = (cx, cy, cz)
        b0 = self.add_v(cx - hx, cy - hy, cz - hz,   0, 255)
        b1 = self.add_v(cx + hx, cy - hy, cz - hz, 255, 255)
        b2 = self.add_v(cx + hx, cy + hy, cz - hz, 255,   0)
        b3 = self.add_v(cx - hx, cy + hy, cz - hz,   0,   0)
        f0 = self.add_v(cx - hx, cy - hy, cz + hz, 255, 255)
        f1 = self.add_v(cx + hx, cy - hy, cz + hz,   0, 255)
        f2 = self.add_v(cx + hx, cy + hy, cz + hz,   0,   0)
        f3 = self.add_v(cx - hx, cy + hy, cz + hz, 255,   0)
        tm = top_mat if top_mat is not None else mat
        fm = front_mat if front_mat is not None else mat
        bm = back_mat if back_mat is not None else mat
        tt = top_tex if top_tex is not None else tex
        ft = front_tex if front_tex is not None else tex
        bt = back_tex if back_tex is not None else tex
        self.add_quad(b3, b2, b1, b0, bm, bt, flags, c)   # rear (-Z)
        self.add_quad(f0, f1, f2, f3, fm, ft, flags, c)   # front (+Z)
        self.add_quad(b3, f3, f2, b2, tm, tt, flags, c)   # top (+Y)
        self.add_quad(b0, b1, f1, f0, mat, tex, flags, c) # bottom (-Y)
        self.add_quad(b1, b2, f2, f1, mat, tex, flags, c) # right (+X)
        self.add_quad(f0, f3, b3, b0, mat, tex, flags, c) # left (-X)

    def add_taper_box(self, cx, cy, cz, hx0, hz0, hx1, hz1, hy, mat, tex=TEX_NONE, flags=E3D_FLAT,
                      top_mat=None, front_mat=None, front_tex=None):
        """Tapered architectural frustum (wide base hx0/hz0 -> sleek top hx1/hz1)."""
        c = (cx, cy, cz)
        b0 = self.add_v(cx - hx0, cy - hy, cz - hz0,   0, 255)
        b1 = self.add_v(cx + hx0, cy - hy, cz - hz0, 255, 255)
        b2 = self.add_v(cx + hx0, cy - hy, cz + hz0,   0, 255)
        b3 = self.add_v(cx - hx0, cy - hy, cz + hz0, 255, 255)
        t0 = self.add_v(cx - hx1, cy + hy, cz - hz1,   0,   0)
        t1 = self.add_v(cx + hx1, cy + hy, cz - hz1, 255,   0)
        t2 = self.add_v(cx + hx1, cy + hy, cz + hz1,   0,   0)
        t3 = self.add_v(cx - hx1, cy + hy, cz + hz1, 255,   0)
        tm = top_mat if top_mat is not None else mat
        fm = front_mat if front_mat is not None else mat
        ft = front_tex if front_tex is not None else tex
        self.add_quad(t0, t1, b1, b0, fm, ft, flags, c)   # -Z (faces player!)
        self.add_quad(t2, t3, b3, b2, mat, tex, flags, c) # +Z
        self.add_quad(t1, t2, b2, b1, mat, tex, flags, c) # +X
        self.add_quad(t3, t0, b0, b3, mat, tex, flags, c) # -X
        self.add_quad(t0, t3, t2, t1, tm, tex, flags, c)  # top
        self.add_quad(b0, b1, b2, b3, mat, tex, flags, c) # bottom

    def add_prism_z(self, pts_back, pts_front, mat, tex=TEX_NONE, flags=E3D_FLAT,
                    cap_back=True, cap_front=True, back_mat=None, back_tex=None):
        n = len(pts_back)
        bi = [self.add_v(*p, (i * 255) // max(1, n - 1), 255) for i, p in enumerate(pts_back)]
        fi = [self.add_v(*p, (i * 255) // max(1, n - 1), 0)   for i, p in enumerate(pts_front)]
        all_p = pts_back + pts_front
        ctr = (sum(p[0] for p in all_p)/len(all_p),
               sum(p[1] for p in all_p)/len(all_p),
               sum(p[2] for p in all_p)/len(all_p))
        for i in range(n):
            j = (i + 1) % n
            self.add_quad(bi[i], bi[j], fi[j], fi[i], mat, tex, flags, ctr)
        if cap_back and n >= 3:
            bm = back_mat if back_mat is not None else mat
            bt = back_tex if back_tex is not None else tex
            for i in range(1, n - 1):
                self.add_tri(bi[0], bi[i], bi[i + 1], bm, bt, flags, ctr)
        if cap_front and n >= 3:
            for i in range(1, n - 1):
                self.add_tri(fi[0], fi[i], fi[i + 1], mat, tex, flags, ctr)

    def add_pyramid(self, base_pts, apex, mat, tex=TEX_NONE, flags=E3D_FLAT, cap_base=True, base_mat=None):
        n = len(base_pts)
        bi = [self.add_v(*p, (i * 255) // max(1, n - 1), 255) for i, p in enumerate(base_pts)]
        ai = self.add_v(*apex, 128, 0)
        all_p = list(base_pts) + [apex]
        ctr = (sum(p[0] for p in all_p)/len(all_p),
               sum(p[1] for p in all_p)/len(all_p),
               sum(p[2] for p in all_p)/len(all_p))
        for i in range(n):
            j = (i + 1) % n
            self.add_tri(bi[i], bi[j], ai, mat, tex, flags, ctr)
        if cap_base and n >= 3:
            bm = base_mat if base_mat is not None else mat
            for i in range(1, n - 1):
                self.add_tri(bi[0], bi[i], bi[i + 1], bm, tex, flags, ctr)

    def build_normals(self):
        acc = [[0.0, 0.0, 0.0] for _ in self.verts]
        for i0, i1, i2, _, _, _ in self.tris:
            p0, p1, p2 = self._xyz(i0), self._xyz(i1), self._xyz(i2)
            fn = vnorm(vcross(vsub(p1, p0), vsub(p2, p0)))
            for idx in (i0, i1, i2):
                acc[idx][0] += fn[0]
                acc[idx][1] += fn[1]
                acc[idx][2] += fn[2]
        return [vnorm(tuple(a)) for a in acc]


def build_novax():
    """Sculpted Aerospace NOVA-X Interceptor: chiseled ceramic hull with panel seams,
    reflective sapphire canopy with diagonal specular gleam, swept cobalt-and-white delta wings,
    twin wingtip blaster pods, dorsal V-tail fins & dual recessed jet turbine exhaust nozzles!"""
    m = MeshBuilder("MESH_NOVAX")

    # 1. Razor needle nosecone (+Z = +1.96) -> mid fuselage (+0.38)
    mid_ring = [
        ( 0.00,  0.24,  0.38),
        ( 0.34,  0.04,  0.38),
        ( 0.19, -0.20,  0.38),
        (-0.19, -0.20,  0.38),
        (-0.34,  0.04,  0.38),
    ]
    m.add_pyramid(mid_ring, (0.0, -0.02, 1.96), MAT_WHITE, TEX_HULL_WHITE, E3D_GOURAUD, cap_base=False)

    # 2. Rear sculpted fuselage body (+0.38 -> -1.04) with dark gunmetal turbine bulkhead
    rear_ring = [
        ( 0.00,  0.28, -1.04),
        ( 0.42,  0.05, -1.04),
        ( 0.28, -0.22, -1.04),
        (-0.28, -0.22, -1.04),
        (-0.42,  0.05, -1.04),
    ]
    m.add_prism_z(rear_ring, mid_ring, MAT_WHITE, TEX_HULL_WHITE, E3D_GOURAUD,
                  cap_back=True, cap_front=False, back_mat=MAT_STEEL, back_tex=TEX_ARMOR)

    # 3. Glossy Reflective Sapphire Cockpit Bubble Canopy (with TEX_CANOPY specular sheen!)
    c_ctr = (0.0, 0.13, -0.04)
    cb0 = m.add_v(-0.21, 0.15, -0.58,   0, 255)
    cb1 = m.add_v( 0.21, 0.15, -0.58, 255, 255)
    ct0 = m.add_v(-0.13, 0.46, -0.20,  32,  96)
    ct1 = m.add_v( 0.13, 0.46, -0.20, 224,  96)
    cf0 = m.add_v(-0.16, 0.15,  0.50,  16,  16)
    cf1 = m.add_v( 0.16, 0.15,  0.50, 240,  16)
    cn  = m.add_v( 0.00, 0.14,  0.86, 128,   0)
    m.add_quad(cb0, cb1, ct1, ct0, MAT_CYAN, TEX_CANOPY, E3D_GOURAUD, c_ctr)
    m.add_quad(ct0, ct1, cf1, cf0, MAT_CYAN, TEX_CANOPY, E3D_GOURAUD, c_ctr)
    m.add_tri(cf0, cf1, cn, MAT_CYAN, TEX_CANOPY, E3D_GOURAUD, c_ctr)
    m.add_tri(cb0, ct0, cf0, MAT_CYAN, TEX_CANOPY, E3D_GOURAUD, c_ctr)
    m.add_tri(cb1, cf1, ct1, MAT_CYAN, TEX_CANOPY, E3D_GOURAUD, c_ctr)

    # 4. Twin Swept Sculpted Delta Wings + Wingtip Laser Blaster Pods + Dorsal V-Tail Fins
    for sgn in (-1.0, 1.0):
        # Inner cobalt-blue wing fairing with gold squadron stripe (TEX_HULL_BLUE)
        in_ctr = (sgn * 0.68, -0.04, -0.46)
        r_f_t = m.add_v(sgn * 0.34,  0.10,  0.24,   0,   0)
        r_f_b = m.add_v(sgn * 0.34, -0.13,  0.24,   0,   0)
        r_b_t = m.add_v(sgn * 0.38,  0.11, -1.00,   0, 255)
        r_b_b = m.add_v(sgn * 0.38, -0.13, -1.00,   0, 255)

        m_f_t = m.add_v(sgn * 1.04,  0.02, -0.14, 255,   0)
        m_f_b = m.add_v(sgn * 1.04, -0.13, -0.14, 255,   0)
        m_b_t = m.add_v(sgn * 1.04,  0.03, -1.08, 255, 255)
        m_b_b = m.add_v(sgn * 1.04, -0.12, -1.08, 255, 255)

        m.add_quad(r_f_t, m_f_t, m_b_t, r_b_t, MAT_BLUE,  TEX_HULL_BLUE, E3D_GOURAUD, in_ctr)
        m.add_quad(r_f_b, r_b_b, m_b_b, m_f_b, MAT_BLUE,  TEX_HULL_BLUE, E3D_GOURAUD, in_ctr)
        m.add_quad(r_f_t, r_f_b, m_f_b, m_f_t, MAT_STEEL, TEX_ARMOR,     E3D_FLAT,    in_ctr)
        m.add_quad(r_b_t, m_b_t, m_b_b, r_b_b, MAT_STEEL, TEX_ARMOR,     E3D_FLAT,    in_ctr)

        # Outer ceramic-white swept delta blade (TEX_HULL_WHITE)
        o_f_t = m.add_v(sgn * 1.04,  0.02, -0.14,   0,   0)
        o_f_b = m.add_v(sgn * 1.04, -0.12, -0.14,   0,   0)
        o_b_t = m.add_v(sgn * 1.04,  0.03, -1.08,   0, 255)
        o_b_b = m.add_v(sgn * 1.04, -0.11, -1.08,   0, 255)
        t_f_t = m.add_v(sgn * 1.92, -0.10, -0.80, 255,  32)
        t_f_b = m.add_v(sgn * 1.92, -0.19, -0.80, 255,  32)
        t_b_t = m.add_v(sgn * 1.98, -0.11, -1.18, 255, 255)
        t_b_b = m.add_v(sgn * 1.98, -0.19, -1.18, 255, 255)
        out_ctr = (sgn * 1.48, -0.10, -0.80)

        m.add_quad(o_f_t, t_f_t, t_b_t, o_b_t, MAT_WHITE, TEX_HULL_WHITE, E3D_GOURAUD, out_ctr)
        m.add_quad(o_f_b, o_b_b, t_b_b, t_f_b, MAT_WHITE, TEX_HULL_WHITE, E3D_GOURAUD, out_ctr)
        m.add_quad(o_f_t, o_f_b, t_f_b, t_f_t, MAT_WHITE, TEX_HULL_WHITE, E3D_FLAT,    out_ctr)
        m.add_quad(o_b_t, t_b_t, t_b_b, o_b_b, MAT_STEEL, TEX_ARMOR,      E3D_FLAT,    out_ctr)
        m.add_quad(t_f_t, t_f_b, t_b_b, t_b_t, MAT_BLUE,  TEX_HULL_BLUE,  E3D_FLAT,    out_ctr)

        # Twin Wing-Mounted Laser Blaster Cannon Pods (at wing knuckle x = ±1.04!)
        m.add_box(sgn * 1.04, -0.05, 0.08, 0.11, 0.09, 0.42, MAT_STEEL, TEX_ARMOR, E3D_FLAT,
                  top_mat=MAT_BLUE, front_mat=MAT_GREEN, back_mat=MAT_CYAN)

        # Swept Dorsal V-Tail G-Diffuser Stabilizer Fins (cobalt blue + gold ace trim)
        f_ctr = (sgn * 0.46, 0.38, -0.76)
        fb0 = m.add_v(sgn * 0.30, 0.16, -0.16,   0, 255)
        fb1 = m.add_v(sgn * 0.34, 0.16, -1.04, 255, 255)
        ft0 = m.add_v(sgn * 0.72, 0.76, -0.84,  48,   0)
        ft1 = m.add_v(sgn * 0.78, 0.72, -1.28, 255,   0)
        m.add_quad(fb0, fb1, ft1, ft0, MAT_BLUE, TEX_HULL_BLUE, E3D_TWOSIDED, f_ctr)

        # Dual Recessed Glowing Cyan Plasma Jet Turbine Nozzles!
        eng_b = [
            (sgn * 0.19 - 0.11,  0.07, -1.05),
            (sgn * 0.19 + 0.11,  0.07, -1.05),
            (sgn * 0.19 + 0.09, -0.10, -1.05),
            (sgn * 0.19 - 0.09, -0.10, -1.05),
        ]
        m.add_pyramid(eng_b, (sgn * 0.19, -0.01, -1.34), MAT_CYAN, TEX_NONE, E3D_UNLIT, cap_base=False)

    assert len(m.verts) <= 160, f"novax verts {len(m.verts)}"
    return m


def build_viper():
    """Enemy Twin-Fang Crimson Viper Interceptor: razor-sharp forward-swept blades,
    dark armored canopy, gunmetal engine core & textured crimson armor seams."""
    m = MeshBuilder("MESH_VIPER")
    mid = [(0.0, 0.28, 0.05), (0.36, 0.0, 0.05), (0.0, -0.22, 0.05), (-0.36, 0.0, 0.05)]
    m.add_pyramid(mid, (0.0, -0.02,  1.65), MAT_RED,   TEX_VIPER, E3D_GOURAUD, cap_base=False)
    m.add_pyramid(mid, (0.0,  0.00, -1.20), MAT_STEEL, TEX_ARMOR, E3D_GOURAUD, cap_base=False)

    for sgn in (-1.0, 1.0):
        c = (sgn * 0.9, 0.0, 0.1)
        w0 = m.add_v(sgn * 0.30,  0.08, -0.58,   0, 255)
        w1 = m.add_v(sgn * 0.30, -0.08, -0.58,   0, 255)
        w2 = m.add_v(sgn * 0.32,  0.06,  0.52,   0,   0)
        w3 = m.add_v(sgn * 1.82,  0.20,  1.05, 255,   0)  # razor forward-swept fang tip!
        w4 = m.add_v(sgn * 1.52, -0.08, -0.35, 255, 255)
        m.add_tri(w0, w2, w3, MAT_RED,    TEX_VIPER, E3D_TWOSIDED, c)
        m.add_tri(w0, w3, w4, MAT_ORANGE, TEX_VIPER, E3D_TWOSIDED, c)
        m.add_tri(w1, w4, w3, MAT_STEEL,  TEX_ARMOR, E3D_TWOSIDED, c)

    # Glowing golden visor cockpit & rear amber plasma vent
    m.add_box(0.0, 0.18, 0.36, 0.16, 0.11, 0.30, MAT_GOLD, TEX_CANOPY, E3D_UNLIT)
    assert len(m.verts) <= 160
    return m


def build_frigate():
    """Imperial Sky Cruiser: tiered armored battleship with lit deck ports, hammerhead bow & sponsons."""
    m = MeshBuilder("MESH_FRIGATE")
    # Main tiered hull
    m.add_box(0.0, 0.0, 0.0, 0.68, 0.34, 1.45, MAT_STEEL, TEX_ARMOR, E3D_FLAT,
              top_mat=MAT_WHITE, top_tex=TEX_HULL_WHITE, front_mat=MAT_RED, front_tex=TEX_VIPER)
    # Armored tapered prow beak
    prow = [(-0.62, 0.28, 1.45), (0.62, 0.28, 1.45), (0.56, -0.26, 1.45), (-0.56, -0.26, 1.45)]
    m.add_pyramid(prow, (0.0, 0.0, 1.98), MAT_STEEL, TEX_ARMOR, E3D_FLAT, cap_base=False)
    # Raised tiered command bridge tower with glowing crimson visor
    m.add_taper_box(0.0, 0.56, -0.35, 0.42, 0.52, 0.28, 0.34, 0.26, MAT_RED, TEX_BOSS_DREAD, E3D_FLAT,
                    top_mat=MAT_STEEL, front_mat=MAT_GOLD)
    # Twin side armored weapon nacelles
    for sgn in (-1.0, 1.0):
        m.add_box(sgn * 1.18, -0.05, -0.10, 0.36, 0.24, 0.96, MAT_STEEL, TEX_ARMOR, E3D_FLAT,
                  top_mat=MAT_RED, top_tex=TEX_VIPER, front_mat=MAT_ORANGE, back_mat=MAT_CYAN)
    assert len(m.verts) <= 160
    return m


def build_boss_hull():
    """Towering Sculpted Dreadnought Boss Warship Chassis: overhanging armored bow mandibles,
    tiered upper command bridge citadel with crimson visor, dorsal spine fins & engine pods!"""
    m = MeshBuilder("MESH_BOSS_HULL")
    # 1. Central armored core citadel fuselage
    m.add_box(0.0, 0.10, -0.10, 0.92, 0.52, 1.10, MAT_STEEL, TEX_BOSS_DREAD, E3D_FLAT,
              top_mat=MAT_STEEL, top_tex=TEX_ARMOR, front_mat=MAT_STEEL, front_tex=TEX_BOSS_DREAD)
    # 2. Tiered upper armored bridge tower + glowing crimson command slit
    m.add_taper_box(0.0, 0.96, -0.25, 0.72, 0.65, 0.44, 0.42, 0.36, MAT_STEEL, TEX_BOSS_DREAD, E3D_FLAT,
                    top_mat=MAT_PURPLE, front_mat=MAT_RED, front_tex=TEX_VIPER)
    # Glowing crimson commander bridge visor bar across front of tower (+Z faces player when yaw=PI)
    m.add_box(0.0, 0.96, 0.28, 0.42, 0.11, 0.14, MAT_RED, TEX_NONE, E3D_UNLIT)
    # 3. Twin menacing overhanging armored prow mandibles framing the exposed Reactor Core!
    for sgn in (-1.0, 1.0):
        m.add_box(sgn * 1.12, -0.10, 0.62, 0.34, 0.36, 0.92, MAT_STEEL, TEX_BOSS_DREAD, E3D_FLAT,
                  top_mat=MAT_PURPLE, top_tex=TEX_ARMOR, front_mat=MAT_GOLD, front_tex=TEX_BOSS_DREAD)
        # Beveled jaw claw tip
        claw = [
            (sgn * 0.80,  0.22, 1.54), (sgn * 1.44,  0.22, 1.54),
            (sgn * 1.44, -0.42, 1.54), (sgn * 0.80, -0.42, 1.54),
        ]
        m.add_pyramid(claw, (sgn * 0.98, -0.05, 1.98), MAT_GOLD, TEX_GOLD_TECH, E3D_FLAT, cap_base=False)
        # Swept dorsal armored citadel fins
        f_ctr = (sgn * 0.82, 0.95, -0.45)
        fb0 = m.add_v(sgn * 0.58, 0.62,  0.15,   0, 255)
        fb1 = m.add_v(sgn * 0.62, 0.62, -1.02, 255, 255)
        ft0 = m.add_v(sgn * 1.08, 1.48, -0.35,  64,   0)
        ft1 = m.add_v(sgn * 1.14, 1.38, -1.18, 255,   0)
        m.add_quad(fb0, fb1, ft1, ft0, MAT_PURPLE, TEX_BOSS_DREAD, E3D_TWOSIDED, f_ctr)
    assert len(m.verts) <= 160, f"boss_hull verts {len(m.verts)}"
    return m


def build_boss_wing():
    """Sculpted Dreadnought Turret Wing: beveled armored shield cowling, plasma heatsink & twin cannons."""
    m = MeshBuilder("MESH_BOSS_WING")
    # Sloped outer armor cowling
    m.add_taper_box(0.0, 0.0, 0.0, 1.55, 0.92, 1.18, 0.62, 0.42, MAT_STEEL, TEX_BOSS_DREAD, E3D_FLAT,
                    top_mat=MAT_PURPLE, front_mat=MAT_GOLD, front_tex=TEX_BOSS_DREAD)
    # Recessed glowing crimson energy vent on upper housing
    m.add_box(0.0, 0.45, -0.08, 0.62, 0.09, 0.30, MAT_RED, TEX_NONE, E3D_UNLIT)
    # Twin extended armored plasma laser barrels (+Z faces player when yaw=PI)
    for sgn in (-1.0, 1.0):
        m.add_box(sgn * 0.72, -0.06, 1.08, 0.18, 0.16, 0.58, MAT_STEEL, TEX_ARMOR, E3D_FLAT,
                  top_mat=MAT_RED, front_mat=MAT_FIRE)
    assert len(m.verts) <= 160
    return m


def build_asteroid():
    """Cratered Sculpted 3D Asteroid (spherical UV mapping onto TEX_ASTEROID!)."""
    m = MeshBuilder("MESH_ASTEROID")
    phi = (1.0 + math.sqrt(5.0)) / 2.0
    raw = [
        (-1,  phi, 0), ( 1,  phi, 0), (-1, -phi, 0), ( 1, -phi, 0),
        ( 0, -1,  phi), ( 0,  1,  phi), ( 0, -1, -phi), ( 0,  1, -phi),
        ( phi, 0, -1), ( phi, 0,  1), (-phi, 0, -1), (-phi, 0,  1),
    ]
    scales = [1.14, 0.84, 1.16, 0.90, 1.06, 0.86, 1.15, 0.92, 0.82, 1.18, 0.94, 1.08]
    for i, (x, y, z) in enumerate(raw):
        nx, ny, nz = vnorm((x, y, z))
        r = 1.46 * scales[i]
        u = int(((math.atan2(nz, nx) / (2.0 * math.pi)) + 0.5) * 255)
        v = int((0.5 - math.asin(max(-1.0, min(1.0, ny))) / math.pi) * 255)
        m.add_v(nx * r, ny * r, nz * r, u, v)
    faces = [
        (0,11,5), (0,5,1), (0,1,7), (0,7,10), (0,10,11),
        (1,5,9), (5,11,4), (11,10,2), (10,7,6), (7,1,8),
        (3,9,4), (3,4,2), (3,2,6), (3,6,8), (3,8,9),
        (4,9,5), (2,4,11), (6,2,10), (8,6,7), (9,8,1),
    ]
    for i, (a, b, c) in enumerate(faces):
        mat = MAT_ROCK if (i % 3 == 0) else MAT_TERRAIN
        m.add_tri(a, b, c, mat, TEX_ASTEROID, E3D_GOURAUD, (0.0, 0.0, 0.0))
    return m


def build_mountain():
    """Asymmetric Sculpted Twin-Peak Coastal Island / Canyon Massif (textured cliffs + lush foliage!)."""
    m = MeshBuilder("MESH_MOUNTAIN")
    n = 8
    base, mid, ridge = [], [], []
    # Craggy asymmetric radii so no two angles look like a uniform cone!
    r_base = [1.92, 1.48, 1.85, 1.38, 1.76, 1.52, 1.95, 1.44]
    r_mid  = [1.18, 0.88, 1.24, 0.82, 1.05, 0.92, 1.22, 0.86]
    y_mid  = [0.18, -0.05, 0.34, 0.08, 0.22, -0.10, 0.28, 0.04]
    r_top  = [0.52, 0.38, 0.58, 0.32, 0.44, 0.36, 0.48, 0.34]
    y_top  = [1.15, 0.88, 1.28, 0.92, 1.02, 0.82, 1.10, 0.90]
    for i in range(n):
        a = i * 2.0 * math.pi / n
        ca, sa = math.cos(a), math.sin(a)
        u = (i * 255) // n
        base.append(m.add_v(ca * r_base[i], -1.42, sa * r_base[i], u, 255))
        mid.append( m.add_v(ca * r_mid[i] + 0.12, y_mid[i], sa * r_mid[i], (u + 32) & 255, 140))
        ridge.append(m.add_v(ca * r_top[i] + 0.16, y_top[i], sa * r_top[i] - 0.08, u, 48))

    pk = m.add_v(0.22, 1.92, -0.10, 128, 0)
    ctr = (0.05, 0.0, -0.02)
    for i in range(n):
        j = (i + 1) % n
        # Lower coastal forest slope (TEX_FOREST!)
        m.add_quad(base[i], base[j], mid[j], mid[i], MAT_TERRAIN, TEX_FOREST, E3D_GOURAUD, ctr)
        # Sheer craggy mid-cliff stratum (TEX_CLIFF!)
        m.add_quad(mid[i], mid[j], ridge[j], ridge[i], MAT_ROCK, TEX_CLIFF, E3D_GOURAUD, ctr)
        # Jagged rocky alpine peak summit (TEX_CLIFF!)
        m.add_tri(ridge[i], ridge[j], pk, MAT_ROCK, TEX_CLIFF, E3D_GOURAUD, ctr)
    assert len(m.verts) <= 160
    return m


def build_arch():
    """Futuristic Architectural Suspension Mega-Gate: tapered steel pylons with cross-truss,
    hazard trim & cyan beacons, angled inner knee braces & sculpted chamfered truss deck!"""
    m = MeshBuilder("MESH_ARCH")
    # Tapered left & right armored gate pylons (TEX_ARCH with cyan flight beacons!)
    for sgn in (-1.0, 1.0):
        m.add_taper_box(sgn * 1.56, -0.08, 0.0, 0.44, 0.52, 0.30, 0.38, 1.66,
                        MAT_WHITE, TEX_ARCH, E3D_FLAT, top_mat=MAT_BLUE, front_mat=MAT_WHITE, front_tex=TEX_ARCH)
        # Diagonal inner architectural chamfer strut connecting pillar to overhead bridge!
        m.add_box(sgn * 1.16, 1.12, 0.0, 0.24, 0.24, 0.34, MAT_STEEL, TEX_ARMOR, E3D_FLAT, front_mat=MAT_CYAN)
    # Sculpted chamfered overhead command bridge deck
    m.add_taper_box(0.0, 1.56, 0.0, 1.96, 0.50, 1.72, 0.38, 0.28,
                    MAT_WHITE, TEX_ARCH, E3D_FLAT, top_mat=MAT_BLUE, front_mat=MAT_WHITE, front_tex=TEX_ARCH)
    # Glowing cyan central flight-corridor guidance beacon strip under bridge
    m.add_box(0.0, 1.24, 0.0, 0.72, 0.07, 0.16, MAT_CYAN, TEX_NONE, E3D_UNLIT)
    assert len(m.verts) <= 160
    return m


def build_ring():
    """Glowing 10-Sided Sci-Fi Warp Boost Ring (etched gold tech + glowing cyan core channel!)."""
    m = MeshBuilder("MESH_RING")
    n = 10
    r_out, r_in, hz = 1.66, 1.30, 0.22
    fo, fi, bo, bi = [], [], [], []
    for i in range(n):
        a = i * 2.0 * math.pi / n
        ca, sa = math.cos(a), math.sin(a)
        u = (i * 255) // n
        fo.append(m.add_v(ca * r_out, sa * r_out,  hz, u,   0))
        fi.append(m.add_v(ca * r_in,  sa * r_in,   hz, u, 255))
        bo.append(m.add_v(ca * r_out, sa * r_out, -hz, u,   0))
        bi.append(m.add_v(ca * r_in,  sa * r_in,  -hz, u, 255))
    for i in range(n):
        j = (i + 1) % n
        a = (i + 0.5) * 2.0 * math.pi / n
        rc = (math.cos(a) * ((r_out + r_in) * 0.5), math.sin(a) * ((r_out + r_in) * 0.5), 0.0)
        m.add_quad(fo[i], fo[j], fi[j], fi[i], MAT_GOLD, TEX_GOLD_TECH, E3D_GOURAUD, rc)
        m.add_quad(bo[j], bo[i], bi[i], bi[j], MAT_GOLD, TEX_GOLD_TECH, E3D_GOURAUD, rc)
        m.add_quad(bo[i], bo[j], fo[j], fo[i], MAT_GOLD, TEX_GOLD_TECH, E3D_GOURAUD, rc)
        m.add_quad(fi[i], fi[j], bi[j], bi[i], MAT_CYAN, TEX_NONE,      E3D_UNLIT,   rc)
    assert len(m.verts) <= 160
    return m


def build_tower():
    """Armored Orbital Trench Citadel Monolith Spire (TEX_TRENCH cyber windows + glowing crown!)."""
    m = MeshBuilder("MESH_TOWER")
    m.add_taper_box(0.0, -0.30, 0.0, 0.66, 0.66, 0.52, 0.52, 1.48,
                    MAT_STEEL, TEX_TRENCH, E3D_FLAT, top_mat=MAT_STEEL, front_mat=MAT_STEEL, front_tex=TEX_TRENCH)
    m.add_box(0.0, 1.32, 0.0, 0.68, 0.24, 0.68, MAT_WHITE, TEX_ARCH, E3D_FLAT,
              top_mat=MAT_BLUE, front_mat=MAT_WHITE, front_tex=TEX_ARCH)
    m.add_box(0.0, 1.66, 0.0, 0.22, 0.16, 0.22, MAT_CYAN, TEX_NONE, E3D_UNLIT)
    assert len(m.verts) <= 160
    return m


def build_boss_core():
    """Faceted Glowing Crystalline Boss Reactor Core."""
    m = MeshBuilder("MESH_BOSS_CORE")
    phi = (1.0 + math.sqrt(5.0)) / 2.0
    raw = [
        (-1,  phi, 0), ( 1,  phi, 0), (-1, -phi, 0), ( 1, -phi, 0),
        ( 0, -1,  phi), ( 0,  1,  phi), ( 0, -1, -phi), ( 0,  1, -phi),
        ( phi, 0, -1), ( phi, 0,  1), (-phi, 0, -1), (-phi, 0,  1),
    ]
    for x, y, z in raw:
        nx, ny, nz = vnorm((x, y, z))
        u = int(((math.atan2(nz, nx) / (2.0 * math.pi)) + 0.5) * 255)
        v = int((0.5 - math.asin(max(-1.0, min(1.0, ny))) / math.pi) * 255)
        m.add_v(nx * 1.45, ny * 1.45, nz * 1.45, u, v)
    faces = [
        (0,11,5), (0,5,1), (0,1,7), (0,7,10), (0,10,11),
        (1,5,9), (5,11,4), (11,10,2), (10,7,6), (7,1,8),
        (3,9,4), (3,4,2), (3,2,6), (3,6,8), (3,8,9),
        (4,9,5), (2,4,11), (6,2,10), (8,6,7), (9,8,1),
    ]
    for i, (a, b, c) in enumerate(faces):
        mat = MAT_RED if (i % 2 == 0) else MAT_FIRE
        m.add_tri(a, b, c, mat, TEX_BOSS_CORE, E3D_GOURAUD, (0.0, 0.0, 0.0))
    return m


def build_powerup():
    """Spinning Faceted Glowing Crystal Power-Up Pod."""
    m = MeshBuilder("MESH_POWERUP")
    ring = [(1.15, 0.0, 0.0), (0.0, 0.0, 1.15), (-1.15, 0.0, 0.0), (0.0, 0.0, -1.15)]
    m.add_pyramid(ring, (0.0,  1.58, 0.0), MAT_GREEN, TEX_CANOPY, E3D_GOURAUD, cap_base=False)
    m.add_pyramid(ring, (0.0, -1.58, 0.0), MAT_CYAN,  TEX_CANOPY, E3D_GOURAUD, cap_base=False)
    return m


def build_debris():
    """Jagged Tumbling Armored Wreckage Shard."""
    m = MeshBuilder("MESH_DEBRIS")
    base = [(-1.2, -0.5, -0.6), (1.3, -0.3, -0.4), (0.2, -0.6, 1.2)]
    m.add_pyramid(base, (0.1, 1.1, 0.1), MAT_FIRE, TEX_ARMOR, E3D_FLAT, cap_base=True, base_mat=MAT_STEEL)
    return m


def clamp_i8(v):
    iv = int(round(v))
    return -127 if iv < -127 else (127 if iv > 127 else iv)


def main():
    os.makedirs(MAIN_DIR, exist_ok=True)
    builders = [
        build_novax(),
        build_viper(),
        build_frigate(),
        build_boss_hull(),
        build_asteroid(),
        build_mountain(),
        build_arch(),
        build_ring(),
        build_tower(),
        build_boss_core(),
        build_boss_wing(),
        build_powerup(),
        build_debris(),
    ]

    h_path = os.path.join(MAIN_DIR, "meshes.h")
    c_path = os.path.join(MAIN_DIR, "meshes.c")

    with open(h_path, "w") as hf:
        hf.write("// AUTO-GENERATED by tools/gen_meshes.py — NOVA WING High-Detail UV 3D Mesh Library.\n")
        hf.write("#pragma once\n#include \"engine3d.h\"\n\n")
        for b in builders:
            hf.write(f"extern const mesh3d_t {b.name};\n")

    with open(c_path, "w") as cf:
        cf.write("// AUTO-GENERATED by tools/gen_meshes.py — NOVA WING High-Detail UV 3D Mesh Library.\n")
        cf.write("#include \"meshes.h\"\n\n")
        total_v, total_t = 0, 0
        for b in builders:
            norms = b.build_normals()
            vn = f"s_v_{b.name.lower()}"
            tn = f"s_t_{b.name.lower()}"
            total_v += len(b.verts)
            total_t += len(b.tris)
            print(f"  {b.name:16s}: {len(b.verts):3d} verts, {len(b.tris):3d} tris")
            cf.write(f"static const mesh_vert_t {vn}[{len(b.verts)}] = {{\n")
            for (x, y, z, u, v), (nx, ny, nz) in zip(b.verts, norms):
                cf.write(f"    {{{clamp_i8(x*64)},{clamp_i8(y*64)},{clamp_i8(z*64)},"
                         f"{clamp_i8(nx*127)},{clamp_i8(ny*127)},{clamp_i8(nz*127)},{u},{v}}},\n")
            cf.write("};\n")
            cf.write(f"static const mesh_tri_t {tn}[{len(b.tris)}] = {{\n")
            for i0, i1, i2, mat, tex, fl in b.tris:
                cf.write(f"    {{{i0},{i1},{i2},{mat},{tex},{fl}}},\n")
            cf.write("};\n")
            cf.write(f"const mesh3d_t {b.name} = {{{vn}, {len(b.verts)}, {tn}, {len(b.tris)}}};\n\n")
        print(f"Generated {len(builders)} UV-mapped 3D meshes ({total_v} verts, {total_t} tris total) -> {c_path}")


if __name__ == "__main__":
    main()
