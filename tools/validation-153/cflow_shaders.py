#!/usr/bin/env python3
# cflow_shaders.py outdir: writes the GLSL of cflow, compiles it with glslangValidator
# and writes cflow_gen.h (SPIR-V arrays and the case table).
#
# Every case has a test body (GLSL with loops and ifs on the controls "c.*") and a
# function that, for one set of control values, returns the same computation as
# straight line code: no uniform, no branch, no loop. Uniform decisions are taken
# here in Python; decisions that differ per pixel/vertex use mix().
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

STAGES = ("vs", "fs", "cs")
SRCS = ("ubo", "push")
INC = "vec4(0.25, 0.125, 0.0625, 0.03125)"
INC2 = "vec4(0.03125, 0.1875, 0.09375, 0.15625)"

# ---- shader templates ----

VERSION = "#version 450\n"

BLOCK = {
    "ubo": "layout(set = 0, binding = 0, std140) uniform Ctl { vec4 f; ivec4 i; uvec4 u; uvec4 b; } c;\n",
    "push": "layout(push_constant) uniform Ctl { vec4 f; ivec4 i; uvec4 u; uvec4 b; } c;\n",
}

# a 16x16 grid of quads over the whole target
GRID = """   int cell = gl_VertexIndex / 6, k = gl_VertexIndex % 6;
   vec2 corner = vec2(float(k == 1 || k == 4 || k == 5), float(k == 2 || k == 3 || k == 5));
   vec2 p = (vec2(float(cell % 16), float(cell / 16)) + corner) / 16.0;
   gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
   vec4 coords = vec4(p.x, p.y, (p.x + p.y) * 0.5, 1.0 - p.x);
"""


def shader(stage, block, decls, body):
    head = VERSION + block + decls
    if stage == "vs":
        return (head + "layout(location = 0) out vec4 v_out;\nvoid main()\n{\n" + GRID +
                body + "   v_out = res;\n}\n")
    if stage == "fs":
        return (head + "layout(location = 0) in vec4 coords;\nlayout(location = 0) out vec4 o_color;\n"
                "void main()\n{\n" + body + "   o_color = res;\n}\n")
    return (head + "layout(local_size_x = 8, local_size_y = 8) in;\n"
            "layout(set = 0, binding = 1, std430) writeonly buffer Out { vec4 o_data[]; };\n"
            "void main()\n{\n"
            "   uvec2 id = gl_GlobalInvocationID.xy;\n"
            "   vec2 p = (vec2(id) + 0.5) / 64.0;\n"
            "   vec4 coords = vec4(p.x, p.y, (p.x + p.y) * 0.5, 1.0 - p.x);\n"
            + body + "   o_data[id.y * 64u + id.x] = res;\n}\n")


COORDS_VS = (VERSION + "layout(location = 0) out vec4 v_coords;\nvoid main()\n{\n" + GRID +
             "   v_coords = coords;\n}\n")
PASS_FS = (VERSION + "layout(location = 0) in vec4 v_in;\nlayout(location = 0) out vec4 o_color;\n"
           "void main()\n{\n   o_color = v_in;\n}\n")

# ---- cases ----


class Case:
    def __init__(self, name, values, test, ref, decls="", stages=STAGES):
        self.name, self.values, self.test, self.ref = name, values, test, ref
        self.decls, self.stages = decls, stages
        self.seen = {}  # condition name -> outcomes that some value set produced

    def cover(self, what, outcome):
        self.seen.setdefault(what, set()).add(bool(outcome))
        return bool(outcome)


def V(f=(), i=(), u=(), b=()):
    pad = lambda t: (list(t) + [0, 0, 0, 0])[:4]
    return {"f": pad(f), "i": pad(i), "u": pad(u), "b": pad(b)}


def lines(*l):
    return "".join("   " + s + "\n" for s in l)


cases = []

# 1. loops with a uniform iteration count
STEP = "res = res.yzwx + %s;" % INC
FORMS = {
    "bool": ("(c.b.x != 0u ? 6 : 0)", lambda v: 6 if v["b"][0] else 0,
             [V(b=[1]), V(b=[0]), V(b=[7])]),
    "int": ("(c.b.x != 0u ? c.i.x : 0)", lambda v: v["i"][0] if v["b"][0] else 0,
            [V(b=[1], i=[4]), V(b=[0], i=[4]), V(b=[1], i=[1]), V(b=[1], i=[7]), V(b=[1], i=[0])]),
    "sel": ("(c.b.x != 0u ? c.i.x : c.i.y)", lambda v: v["i"][0] if v["b"][0] else v["i"][1],
            [V(b=[1], i=[1, 3]), V(b=[0], i=[1, 3]), V(b=[1], i=[5, 2]), V(b=[0], i=[5, 2])]),
}
LOOPS = {
    "for": "for (int i = 0; i < %s; i++)\n      " + STEP,
    "while": "int i = 0;\n   while (i < %s) {\n      " + STEP + "\n      i++;\n   }",
    "do_while": "int i = 0;\n   do {\n      " + STEP + "\n      i++;\n   } while (i < %s);",
}
for kind, loop in LOOPS.items():
    for form, (expr, count, values) in FORMS.items():
        def ref(cs, v, count=count, kind=kind):
            n = count(v)
            cs.cover("ub", v["b"][0])
            if kind == "do_while":
                n = max(n, 1)
            return lines("vec4 res = coords;", *[STEP] * n)
        cases.append(Case("loop_%s_%s" % (kind, form), values,
                          lines("vec4 res = coords;", loop % expr), ref))

# 2. conditional assignment of a struct
STRUCT_VALUES = [V(f=[1.0], i=[0, 1, 2]), V(f=[0.0], i=[0, 1, 2]), V(f=[-1.0], i=[0, 1, 2]),
                 V(f=[0.5], i=[2, -1, 1])]


def ref_struct(cs, v):
    zero, one = v["i"][0], v["i"][1]
    if cs.cover("f.x > 0", v["f"][0] > 0.0):
        return lines("vec4 res = vec4(coords.w, coords.zyx + float(%d) * 0.5);" % zero)
    return lines("vec4 res = vec4(coords.x, coords.yzx + float(%d) * 0.5);" % one)


cases.append(Case("cond_struct", STRUCT_VALUES, lines(
    "S s = S(coords.x, coords.yzx, c.i.y);",
    "if (c.f.x > 0.0)",
    "   s = S(coords.w, coords.zyx, c.i.x);",
    "vec4 res = vec4(s.a, s.b + float(s.c) * 0.5);"),
    ref_struct, decls="struct S { float a; vec3 b; int c; };\n"))

# 3. the same with a struct in a struct
NESTED = "struct T { int a; mediump vec2 b; };\nstruct S { float a; T b; int c; };\n"
NESTED_OUT = "vec4 res = vec4(s.a, s.b.b + float(s.b.a) * 0.25, float(s.c) * 0.5);"


def nested_ref(a, ta, tb, cc):
    return lines("mediump vec2 tb = %s;" % tb,
                 "vec4 res = vec4(%s, tb + float(%d) * 0.25, float(%d) * 0.5);" % (a, ta, cc))


def ref_nested(cs, v):
    x, y, z = v["i"][:3]
    if cs.cover("f.x > 0", v["f"][0] > 0.0):
        return nested_ref("coords.w", z, "coords.wy", x)
    return nested_ref("coords.x", x, "coords.yz", y)


cases.append(Case("cond_struct_nested", STRUCT_VALUES, lines(
    "S s = S(coords.x, T(c.i.x, coords.yz), c.i.y);",
    "if (c.f.x > 0.0)",
    "   s = S(coords.w, T(c.i.z, coords.wy), c.i.x);",
    NESTED_OUT), ref_nested, decls=NESTED))


# members of the inner struct assigned in nested ifs
def ref_member(cs, v):
    x, y, z = v["i"][:3]
    tb, ta = "coords.yz", x
    if cs.cover("f.x > 0", v["f"][0] > 0.0):
        tb = "coords.zw"
        if cs.cover("f.y > 0", v["f"][1] > 0.0):
            ta = z
    return nested_ref("coords.x", ta, tb, y)


cases.append(Case("cond_struct_member",
    [V(f=[1.0, 1.0], i=[0, 1, 2]), V(f=[1.0, -1.0], i=[0, 1, 2]), V(f=[0.0, 1.0], i=[0, 1, 2]),
     V(f=[-1.0, -1.0], i=[2, -1, 1])],
    lines("S s = S(coords.x, T(c.i.x, coords.yz), c.i.y);",
          "if (c.f.x > 0.0) {",
          "   s.b.b = coords.zw;",
          "   if (c.f.y > 0.0)",
          "      s.b.a = c.i.z;",
          "}",
          NESTED_OUT), ref_member, decls=NESTED))


# 4. conditions on uniforms, one per output component
def chain(name, values, conds):
    """conds: four (GLSL, Python function of the values)"""
    test = ["vec4 res = coords;"]
    for comp, (glsl, _) in zip("xyzw", conds):
        test += ["if (%s)" % glsl, "   res.%s += 1.0;" % comp,
                 "else", "   res.%s = 0.25 - res.%s;" % (comp, comp)]

    def ref(cs, v):
        out = ["vec4 res = coords;"]
        for comp, (glsl, fn) in zip("xyzw", conds):
            if cs.cover(glsl, fn(v["f"], v["i"], v["u"], [bool(x) for x in v["b"]])):
                out.append("res.%s += 1.0;" % comp)
            else:
                out.append("res.%s = 0.25 - res.%s;" % (comp, comp))
        return lines(*out)

    cases.append(Case(name, values, lines(*test), ref))


chain("cond_chain_float",
      [V(f=[1.0, 2.0]), V(f=[2.0, 1.0]), V(f=[1.5, 1.5]), V(f=[-1.0, -2.0]), V(f=[0.0, 0.0])],
      [("c.f.x < c.f.y", lambda f, i, u, b: f[0] < f[1]),
       ("c.f.x > c.f.y", lambda f, i, u, b: f[0] > f[1]),
       ("c.f.x == c.f.y", lambda f, i, u, b: f[0] == f[1]),
       ("c.f.x != c.f.y", lambda f, i, u, b: f[0] != f[1])])
chain("cond_chain_int",
      [V(i=[-3, 2]), V(i=[2, -3]), V(i=[-1, -1]), V(i=[0x7fffffff, -0x80000000]),
       V(i=[-0x80000000, 0x7fffffff])],
      [("c.i.x < c.i.y", lambda f, i, u, b: i[0] < i[1]),
       ("c.i.x >= c.i.y", lambda f, i, u, b: i[0] >= i[1]),
       ("c.i.x == c.i.y", lambda f, i, u, b: i[0] == i[1]),
       ("c.i.x != c.i.y", lambda f, i, u, b: i[0] != i[1])])
chain("cond_chain_uint",
      [V(u=[1, 0x80000000, 2, 0]), V(u=[0xffffffff, 1, 5, 7]), V(u=[7, 7, 7, 7]),
       V(u=[0x10000, 2, 0x10001, 0xffffffff])],
      [("c.u.x < c.u.y", lambda f, i, u, b: u[0] < u[1]),
       ("c.u.x >= c.u.y", lambda f, i, u, b: u[0] >= u[1]),
       ("c.u.x < c.u.z", lambda f, i, u, b: u[0] < u[2]),
       ("c.u.w >= c.u.y", lambda f, i, u, b: u[3] >= u[1])])
chain("cond_chain_logic",
      [V(b=[n & 1, n >> 1 & 1, n >> 2 & 1, n >> 3 & 1]) for n in (0, 1, 2, 3, 5, 6, 10, 13, 15)],
      [("c.b.x != 0u && c.b.y != 0u", lambda f, i, u, b: b[0] and b[1]),
       ("c.b.x != 0u || c.b.z != 0u", lambda f, i, u, b: b[0] or b[2]),
       ("!(c.b.x != 0u)", lambda f, i, u, b: not b[0]),
       ("(c.b.y != 0u) ^^ (c.b.w != 0u)", lambda f, i, u, b: b[1] != b[3])])
chain("cond_chain_mixed",
      [V(f=[1.0, 2.0], i=[-1, 1], u=[1, 2], b=[1, 1]), V(f=[2.0, 1.0], i=[1, -1], u=[2, 1], b=[0, 1]),
       V(f=[1.0, 1.0], i=[3, 3], u=[3, 3], b=[0, 0]), V(f=[1.0, 2.0], i=[1, -1], u=[1, 2], b=[1, 0]),
       V(f=[3.0, 3.0], i=[-2, 4], u=[0x80000000, 1], b=[0, 1])],
      [("c.f.x < c.f.y && c.i.x < c.i.y", lambda f, i, u, b: f[0] < f[1] and i[0] < i[1]),
       ("c.f.x > c.f.y || c.u.x >= c.u.y", lambda f, i, u, b: f[0] > f[1] or u[0] >= u[1]),
       ("!(c.i.x == c.i.y) && (c.b.x != 0u || !(c.b.y != 0u))",
        lambda f, i, u, b: i[0] != i[1] and (b[0] or not b[1])),
       ("(c.f.x == c.f.y) ^^ (c.u.x < c.u.y)", lambda f, i, u, b: (f[0] == f[1]) != (u[0] < u[1]))])


# 5. uniform and per pixel (vertex) conditions nested in each other
def sel(cond, then, other):
    return "res = mix(%s, %s, bvec4(%s));" % (other, then, cond)


def ref_u_in_v(cs, v):
    if cs.cover("b.x", v["b"][0]):
        then = "res + vec4(1.0, 0.5, 0.0, 0.0)"
    else:
        then = "res + vec4(0.0, 0.0, 0.75, 0.25)"
    other = "res.wzyx" if cs.cover("f.x > f.y", v["f"][0] > v["f"][1]) else "res + vec4(0.0, 2.0, 0.0, 0.0)"
    return lines("vec4 res = coords;", sel("coords.x > 0.45", then, other))


cases.append(Case("mix_uniform_in_varying",
    [V(f=[2.0, 1.0], b=[1]), V(f=[1.0, 2.0], b=[1]), V(f=[2.0, 1.0], b=[0]), V(f=[1.0, 2.0], b=[0])],
    lines("vec4 res = coords;",
          "if (coords.x > 0.45) {",
          "   if (c.b.x != 0u)",
          "      res.xy += vec2(1.0, 0.5);",
          "   else",
          "      res.zw += vec2(0.75, 0.25);",
          "} else {",
          "   if (c.f.x > c.f.y)",
          "      res = res.wzyx;",
          "   else",
          "      res.y += 2.0;",
          "}"), ref_u_in_v))


def ref_v_in_u(cs, v):
    out = ["vec4 res = coords;"]
    if cs.cover("b.x", v["b"][0]):
        out.append(sel("coords.x > 0.45", "res + vec4(1.0, 0.0, 0.0, 0.0)", "res + vec4(0.0, 0.5, 0.0, 0.0)"))
    else:
        out.append(sel("coords.y > 0.3", "res.yzwx", "res + vec4(0.0, 0.0, 0.0, 0.25)"))
    if cs.cover("i.x < i.y", v["i"][0] < v["i"][1]):
        out.append(sel("coords.z > 0.6", "res + vec4(0.0, 0.0, 1.0, 0.0)", "res"))
    return lines(*out)


cases.append(Case("mix_varying_in_uniform",
    [V(i=[1, 2], b=[1]), V(i=[2, 1], b=[1]), V(i=[1, 2], b=[0]), V(i=[2, 1], b=[0])],
    lines("vec4 res = coords;",
          "if (c.b.x != 0u) {",
          "   if (coords.x > 0.45)",
          "      res.x += 1.0;",
          "   else",
          "      res.y += 0.5;",
          "} else {",
          "   if (coords.y > 0.3)",
          "      res = res.yzwx;",
          "   else",
          "      res.w += 0.25;",
          "}",
          "if (c.i.x < c.i.y) {",
          "   if (coords.z > 0.6)",
          "      res.z += 1.0;",
          "}"), ref_v_in_u))


def ref_break(cs, v):
    count, stop, vstop = v["i"][:3]
    out = ["vec4 res = coords;", "bool alive = true;"]
    for i in range(count):
        if cs.cover("uniform break", v["b"][0] and i == stop):
            break
        if cs.cover("i >= i.z", i >= vstop):
            out.append("alive = alive && !(coords.x > 0.45);")
        out.append(sel("alive", "res.yzwx + " + INC, "res"))
        if cs.cover("b.y", v["b"][1]):
            out.append("res.x = mix(res.x, res.x + 0.125, alive && coords.y > 0.5);")
    return lines(*out)


cases.append(Case("mix_loop_break",
    [V(i=[6, 3, 2], b=[1, 1]), V(i=[6, 3, 2], b=[0, 1]), V(i=[6, 1, 4], b=[1, 0]),
     V(i=[5, 0, 2], b=[1, 1]), V(i=[5, 0, 2], b=[0, 0])],
    lines("vec4 res = coords;",
          "for (int i = 0; i < c.i.x; i++) {",
          "   if (c.b.x != 0u && i == c.i.y)",
          "      break;",
          "   if (coords.x > 0.45 && i >= c.i.z)",
          "      break;",
          "   " + STEP,
          "   if (c.b.y != 0u) {",
          "      if (coords.y > 0.5)",
          "         res.x += 0.125;",
          "   }",
          "}"), ref_break))


def ref_continue(cs, v):
    count, skip, vskip = v["i"][:3]
    out = ["vec4 res = coords;"]
    for i in range(count):
        if cs.cover("uniform continue", v["b"][0] and i == skip):
            continue
        if cs.cover("varying/uniform continue", v["f"][0] > 0.0 and i < vskip):
            out.append(sel("coords.x > 0.45", "res", "res.yzwx + " + INC))
        else:
            out.append(STEP)
    return lines(*out)


cases.append(Case("mix_loop_continue",
    [V(f=[1.0], i=[6, 3, 2], b=[1]), V(f=[1.0], i=[6, 3, 2], b=[0]), V(f=[-1.0], i=[6, 1, 4], b=[1]),
     V(f=[1.0], i=[5, 0, 5], b=[1]), V(f=[0.0], i=[5, 0, 2], b=[0])],
    lines("vec4 res = coords;",
          "for (int i = 0; i < c.i.x; i++) {",
          "   if (c.b.x != 0u && i == c.i.y)",
          "      continue;",
          "   if (coords.x > 0.45) {",
          "      if (c.f.x > 0.0 && i < c.i.z)",
          "         continue;",
          "   }",
          "   " + STEP,
          "}"), ref_continue))


# 6. selects
def ref_ternary(cs, v):
    a = "coords" if cs.cover("f.x > 0", v["f"][0] > 0.0) else "coords.wzyx"
    b = "coords.yzwx" if cs.cover("i.x < i.y", v["i"][0] < v["i"][1]) else "coords.zwxy"
    d = "a" if cs.cover("b.x", v["b"][0]) else "b"
    e = "a * 0.25" if cs.cover("u.x >= u.y", v["u"][0] >= v["u"][1]) else "b * 0.5"
    return lines("vec4 a = %s;" % a, "vec4 b = %s;" % b, "vec4 res = %s + %s;" % (d, e))


cases.append(Case("ternary",
    [V(f=[1.0], i=[1, 2], u=[2, 1], b=[1]), V(f=[-1.0], i=[2, 1], u=[1, 2], b=[1]),
     V(f=[1.0], i=[2, 1], u=[1, 0x80000000], b=[0]), V(f=[0.0], i=[-1, 0], u=[5, 5], b=[0])],
    lines("vec4 a = c.f.x > 0.0 ? coords : coords.wzyx;",
          "vec4 b = c.i.x < c.i.y ? coords.yzwx : coords.zwxy;",
          "vec4 d = c.b.x != 0u ? a : b;",
          "vec4 res = d + (c.u.x >= c.u.y ? a * 0.25 : b * 0.5);"), ref_ternary))


# 7. discard: the reference draws everything, cflow.c expects the clear colour in the
# columns >= disc_x (coords.x > 0.5) and the rows >= disc_y (coords.y > 0.75)
def ref_discard(cs, v):
    v["disc_x"] = 32 if cs.cover("b.x", v["b"][0]) else 64
    v["disc_y"] = 48 if cs.cover("f.x > 0", v["f"][0] > 0.0) else 64
    return lines("vec4 res = coords;")


cases.append(Case("discard_uniform",
    [V(f=[-1.0], b=[1]), V(f=[-1.0], b=[0]), V(f=[1.0], b=[1]), V(f=[1.0], b=[0])],
    lines("if (c.b.x != 0u && coords.x > 0.5)",
          "   discard;",
          "if (c.f.x > 0.0 && coords.y > 0.75)",
          "   discard;",
          "vec4 res = coords;"), ref_discard, stages=("fs",)))

# 8. two uniform count loops, the second depending on the first uniform condition
STEP2 = "res = res.wxyz + %s;" % INC2


def ref_two(cs, v):
    f, i, b = v["f"], v["i"], v["b"]
    first = cs.cover("first", b[0] and f[0] < f[1])
    out = ["vec4 res = coords;"] + [STEP] * (i[0] if first else i[1])
    out += [STEP2] * (i[2] if cs.cover("first || b.y", first or b[1]) else i[3])
    if first:
        out.append("res.x += 1.0;")
    return lines(*out)


cases.append(Case("loop_select_two",
    [V(f=[1.0, 2.0], i=[2, 4, 3, 1], b=[1, 0]), V(f=[2.0, 1.0], i=[2, 4, 3, 1], b=[1, 0]),
     V(f=[1.0, 2.0], i=[2, 4, 3, 1], b=[0, 1]), V(f=[1.0, 2.0], i=[5, 0, 0, 3], b=[0, 0]),
     V(f=[1.0, 2.0], i=[5, 0, 0, 3], b=[1, 1])],
    lines("bool first = c.b.x != 0u && c.f.x < c.f.y;",
          "vec4 res = coords;",
          "for (int i = 0; i < (first ? c.i.x : c.i.y); i++)",
          "   " + STEP,
          "for (int j = 0; j < ((first || c.b.y != 0u) ? c.i.z : c.i.w); j++)",
          "   " + STEP2,
          "if (first)",
          "   res.x += 1.0;"), ref_two))


def ref_counter(cs, v):
    i = v["i"]
    first = cs.cover("first", v["b"][0])
    n = i[0] if first else i[1]
    second = cs.cover("second", n > i[2])
    out = ["vec4 res = coords;"] + [STEP] * n + [STEP2] * (2 if second else i[3])
    if cs.cover("second && !first", second and not first):
        out.append("res.y += 1.0;")
    return lines(*out)


cases.append(Case("loop_counter_two",
    [V(i=[4, 1, 2, 5], b=[1]), V(i=[4, 1, 2, 5], b=[0]), V(i=[1, 4, 2, 5], b=[0]),
     V(i=[1, 4, 2, 5], b=[1]), V(i=[0, 0, 0, 0], b=[1])],
    lines("bool first = c.b.x != 0u;",
          "vec4 res = coords;",
          "int n = 0;",
          "for (int i = 0; i < (first ? c.i.x : c.i.y); i++) {",
          "   " + STEP,
          "   n++;",
          "}",
          "bool second = n > c.i.z;",
          "for (int j = 0; j < (second ? 2 : c.i.w); j++)",
          "   " + STEP2,
          "if (second && !first)",
          "   res.y += 1.0;"), ref_counter))

# 9. a continue out of two nested switches, each with a break in the middle of a case
A, B, C = STEP, "res = res.wxyz + %s;" % INC2, "res = res.zwxy + 0.125;"


def ref_switches(cs, v):
    count, outer, inner, when = v["i"]
    out = ["vec4 res = coords;", "bool skip;"]
    for i in range(count):
        out.append("skip = false;")
        if cs.cover("outer case", outer == 1):
            if cs.cover("inner case", inner == 2):
                if cs.cover("continue", i == when):
                    out.append("skip = coords.x > 0.45 && !(coords.y > 0.5);")
                out.append(sel("!skip && !(coords.y > 0.5)", A[6:-1], "res"))
            else:
                out.append(B)
            out.append(sel("!skip && !(coords.z > 0.6)", B[6:-1], "res"))
        else:
            out.append(A)
        out.append(sel("!skip", C[6:-1], "res"))
    return lines(*out)


cases.append(Case("switch_continue",
    [V(i=[4, 1, 2, 1]), V(i=[4, 1, 2, 0]), V(i=[4, 1, 2, 9]), V(i=[3, 1, 0, 1]), V(i=[3, 0, 2, 1])],
    lines("vec4 res = coords;",
          "for (int i = 0; i < c.i.x; i++) {",
          "   switch (c.i.y) {",
          "   case 1:",
          "      switch (c.i.z) {",
          "      case 2:",
          "         if (coords.y > 0.5)",
          "            break;",
          "         if (coords.x > 0.45 && i == c.i.w)",
          "            continue;",
          "         " + A,
          "         break;",
          "      default:",
          "         " + B,
          "         break;",
          "      }",
          "      if (coords.z > 0.6)",
          "         break;",
          "      " + B,
          "      break;",
          "   default:",
          "      " + A,
          "      break;",
          "   }",
          "   " + C,
          "}"), ref_switches))

# ---- output ----


def c_int(x):
    return "INT32_MIN" if x == -0x80000000 else str(x)


def describe(v):
    return "f=%s i=%s u=%s b=%s" % tuple(",".join(str(x) for x in v[k]) for k in "fiub")


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    sources = {}  # (stage, text) -> name, identical shaders are compiled once

    def add(name, stage, text):
        return sources.setdefault((stage, text), name)

    def spv(name):
        return "SPV(%s)" % name

    coords_vs = add("cf_coords_vs", "vs", COORDS_VS)
    pass_fs = add("cf_pass_fs", "fs", PASS_FS)
    tables, rows = [], []
    for cs in cases:
        refs = []
        for n, v in enumerate(cs.values):
            v.setdefault("disc_x", 64)
            v.setdefault("disc_y", 64)
            body = cs.ref(cs, v)
            refs.append([spv(add("cf_%s_v%d_%s_ref" % (cs.name, n, s), s, shader(s, "", "", body)))
                         if s in cs.stages else "NOSPV" for s in STAGES])
        missing = [k for k, seen in cs.seen.items() if len(seen) != 2]
        if missing:
            sys.exit("%s: only one outcome of %s" % (cs.name, missing))
        tables.append("static const Values cf_values_%s[] = {\n" % cs.name)
        for v, ref in zip(cs.values, refs):
            tables.append('   {{{%s}, {%s}, {%s}, {%s}}, "%s", %d, %d,\n    {%s}},\n' % (
                ", ".join("%rf" % float(x) for x in v["f"]), ", ".join(c_int(x) for x in v["i"]),
                ", ".join("%uu" % x for x in v["u"]), ", ".join("%uu" % x for x in v["b"]),
                describe(v), v["disc_x"], v["disc_y"], ", ".join(ref)))
        tables.append("};\n")
        tests = []
        for s in STAGES:
            tests.append("{%s}" % ", ".join(
                spv(add("cf_%s_%s_%s" % (cs.name, s, src), s, shader(s, BLOCK[src], cs.decls, cs.test)))
                if s in cs.stages else "NOSPV" for src in SRCS))
        rows.append('   {"%s", cf_values_%s, COUNT(cf_values_%s),\n    {%s}},\n' %
                    (cs.name, cs.name, cs.name, ", ".join(tests)))

    ext = {"vs": "vert", "fs": "frag", "cs": "comp"}

    def compile_one(item):
        (stage, text), name = item
        path = os.path.join(out, "%s.%s" % (name, ext[stage]))
        with open(path, "w", newline="\n") as f:
            f.write(text)
        r = subprocess.run(["glslangValidator", "-V", "--target-env", "vulkan1.1", "--vn", name,
                            "-o", os.path.join(out, name + ".h"), path], capture_output=True, text=True)
        return None if r.returncode == 0 else "glslang failed: %s\n%s%s" % (path, r.stdout, r.stderr)

    with ThreadPoolExecutor(os.cpu_count()) as pool:
        errors = [e for e in pool.map(compile_one, sources.items()) if e]
    if errors:
        sys.exit(errors[0])

    with open(os.path.join(out, "cflow_gen.h"), "w", newline="\n") as f:
        f.write("/* written by cflow_shaders.py */\n")
        f.writelines('#include "%s.h"\n' % name for name in sources.values())
        f.write("static const Spv spv_coords_vs = SPV(%s), spv_pass_fs = SPV(%s);\n" % (coords_vs, pass_fs))
        f.writelines(tables)
        f.write("static const Case cases[] = {\n")
        f.writelines(rows)
        f.write("};\n")
    checks = sum(len(c.values) * len(c.stages) * len(SRCS) for c in cases)
    print("%d cases, %d shaders, %d checks" % (len(cases), len(sources), checks))


main()
