"""Rebuild Nene's glTF from the repository OBJ using only the Python standard library."""

import json
import math
import struct
from pathlib import Path

DIRECTORY = Path(__file__).resolve().parents[1] / "assets/models/momosuzu_nene_posed"

# Joint pivots in the original posed mesh, in model space (+Y up, +Z forward).
RIG = {
    "Root": (None, (0, 0, 0)),
    "Hips": ("Root", (0, 2.19, -.19)),
    "Spine": ("Hips", (.06, 2.59, -.12)),
    "Chest": ("Spine", (.13, 2.95, .04)),
    "Neck": ("Chest", (.15, 3.42, -.05)),
    "Head": ("Neck", (.15, 3.59, -.05)),
    "UpperArm_L": ("Chest", (.43, 3.23, .05)),
    "Forearm_L": ("UpperArm_L", (.73, 3.12, .37)),
    "Hand_L": ("Forearm_L", (.90, 3.27, .91)),
    "UpperArm_R": ("Chest", (-.14, 3.24, .06)),
    "Forearm_R": ("UpperArm_R", (-.42, 3.08, .35)),
    "Hand_R": ("Forearm_R", (-.54, 3.37, .79)),
    "UpperLeg_L": ("Hips", (.16, 2.19, -.20)),
    "LowerLeg_L": ("UpperLeg_L", (.11, 1.33, -.15)),
    "Foot_L": ("LowerLeg_L", (-.04, .31, -.38)),
    "UpperLeg_R": ("Hips", (-.14, 2.19, -.21)),
    "LowerLeg_R": ("UpperLeg_R", (-.54, 1.66, -.71)),
    "Foot_R": ("LowerLeg_R", (-.78, 1.41, -1.84)),
}
JOINTS = list(RIG)[1:]


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def unit(v):
    length = math.hypot(*v)
    return tuple(x / length for x in v)


def cross(a, b):
    x, y, z = a[:3]
    u, v, w = b[:3]
    return y*w-z*v, z*u-x*w, x*v-y*u


def multiply(a, b):
    return tuple(a[3]*b[i] + b[3]*a[i] + c for i, c in enumerate(cross(a, b))) + (
        a[3]*b[3] - sum(a[i]*b[i] for i in range(3)),)


def relative(parent, child):
    x, y, z, w = parent
    return multiply((-x, -y, -z, w), child)


def align(a, b):
    a, b = unit(a), unit(b)
    return unit((*cross(a, b), 1 + sum(x*y for x, y in zip(a, b))))


def rotation(x=0, y=0, z=0):
    q = (0, 0, 0, 1)
    for i, angle in enumerate((x, y, z)):
        half = math.radians(angle) / 2
        q = multiply(tuple(math.sin(half) if j == i else 0 for j in range(3)) + (math.cos(half),), q)
    return q


def weights(i, y):
    # Original OBJ position indices, before splitting vertices at UV/normal seams.
    if 57 <= i <= 118 or 185 <= i <= 198 or 254 <= i <= 257:
        return {"Head": 1}
    if 119 <= i <= 126:
        return {"Neck": 1}
    if i < 20 or 127 <= i <= 184:
        side = "_R" if i < 10 or 127 <= i <= 139 or 152 <= i <= 167 else "_L"
        upper, fore, hand = (part + side for part in ("UpperArm", "Forearm", "Hand"))
        if i < 20 or i in (127, 128, 140, 141):
            return {upper: .8, "Chest": .2}
        if i in (129, 130, 131, 142, 143, 152, 168, 169):
            return {fore: .55, hand: .45}
        if 132 <= i <= 139 or 144 <= i <= 151:
            return {upper: .45, fore: .55}
        return {hand: 1}
    if 216 <= i <= 253 or 53 <= i <= 56:
        side = "_R" if 216 <= i <= 233 else "_L"
        upper, lower, foot = (part + side for part in ("UpperLeg", "LowerLeg", "Foot"))
        if 53 <= i <= 56:
            return {lower: 1}
        if i in (244, 245):
            return {upper: .4, "Hips": .6}
        if 226 <= i <= 229 or 246 <= i <= 249:
            return {foot: 1}
        if 220 <= i <= 223 or 238 <= i <= 241:
            return {lower: .45, foot: .55}
        return {upper: .55, lower: .45}
    if y < 2.35:
        return {"Hips": 1}
    if y < 2.75:
        return {"Hips": .3, "Spine": .7}
    return {"Chest": 1}


def leg(side, height, stride, lift):
    # Solve the two rigid segments in the sagittal plane, keeping the planted foot level.
    upper, lower, foot = (name + side for name in ("UpperLeg", "LowerLeg", "Foot"))
    thigh = sub(RIG[lower][1], RIG[upper][1])
    shin = sub(RIG[foot][1], RIG[lower][1])
    a, b = math.hypot(*thigh), math.hypot(*shin)
    down = height - .31 - lift
    distance = math.hypot(down, stride)
    along = (a*a - b*b + distance*distance) / (2*distance)
    bend = math.sqrt(max(0, a*a - along*along))
    knee = (0, (-along*down + bend*stride)/distance, (along*stride + bend*down)/distance)
    hip_q = align(thigh, knee)
    knee_q = align(shin, sub((0, -down, stride), knee))
    # Align the heel-to-toe axis with +Z and the sole with the floor in the posed OBJ.
    foot_q = rotation(-114.31, 23.81, -16.32) if side == "_R" else rotation(.96, -4.79, 1.33)
    return {upper: hip_q, lower: relative(hip_q, knee_q), foot: relative(knee_q, foot_q)}


def pose(name, phase):
    angle = math.tau * phase
    walk = math.cos(angle) if name == "Move" else 0
    swing = math.sin(angle) if name == "Move" else 0
    breath = (1-math.cos(angle))/2 if name == "Idle" else 0
    gesture = (1-math.cos(angle))/2 if name == "Action" else 0
    height = 2.13 + .024*breath + .055*gesture - .042*walk*walk
    rotations = {
        "Spine": rotation(-2*breath, -4*walk-10*gesture),
        "Chest": rotation(-2*gesture, -5*walk-8*gesture, 3*swing),
        "Head": rotation(3*breath, 5*walk+14*gesture, 4*breath-7*gesture),
        "UpperArm_L": rotation(53+23*walk, 0, -14),
        "Forearm_L": rotation(3, -5, 12),
        "UpperArm_R": rotation(51-23*walk-73*gesture, -14*gesture, 6-26*gesture),
        "Forearm_R": rotation(4-27*gesture, 8, -12),
        "Hand_R": rotation(0, 8*gesture, 24*gesture),
    }
    rotations.update(leg("_L", height, .38*walk, .24*max(0, -swing)))
    rotations.update(leg("_R", height, -.38*walk, .24*max(0, swing)))
    return {("Hips", "translation"): (0, height, -.19),
            **{(joint, "rotation"): q for joint, q in rotations.items()}}


def read_mesh():
    positions, normals, uvs, vertices, indices = [], [], [], {}, []
    for line in (DIRECTORY / "momosuzu_nene_posed.obj").read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        kind, *values = fields
        if kind == "o" and positions:
            break  # The second object duplicates the entire mesh.
        if kind in ("v", "vn", "vt"):
            {"v": positions, "vn": normals, "vt": uvs}[kind].append(tuple(map(float, values)))
        if kind == "f":
            face = [vertices.setdefault(tuple(int(n)-1 for n in v.split("/")), len(vertices)) for v in values]
            for i in range(1, len(face)-1):
                indices.extend((face[0], face[i], face[i+1]))
    assert len(positions) == 264 and len(indices) == 444*3
    attributes = {key: [] for key in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0")}
    for i, uv, normal in vertices:
        p = positions[i]
        skin = weights(i, p[1])
        attributes["POSITION"].append(p)
        attributes["NORMAL"].append(unit(normals[normal]))
        attributes["TEXCOORD_0"].append((uvs[uv][0], 1-uvs[uv][1]))
        attributes["JOINTS_0"].append(([JOINTS.index(j) for j in skin] + [0]*4)[:4])
        attributes["WEIGHTS_0"].append((list(skin.values()) + [0]*4)[:4])
    return attributes, indices


def build():
    data, views, accessors = bytearray(), [], []

    def store(rows, kind, component=5126, bounds=False):
        data.extend(bytes(-len(data) % 4))
        start = len(data)
        fmt = {5126: "f", 5123: "H", 5121: "B"}[component]
        for row in rows:
            data.extend(struct.pack("<" + fmt*len(row), *row))
        accessor = dict(bufferView=len(views), componentType=component, count=len(rows), type=kind)
        if bounds:
            accessor.update(min=list(map(min, zip(*rows))), max=list(map(max, zip(*rows))))
        views.append(dict(buffer=0, byteOffset=start, byteLength=len(data)-start))
        accessors.append(accessor)
        return len(accessors)-1

    attrs, indices = read_mesh()
    attributes = {key: store(rows, "VEC"+str(len(rows[0])), 5121 if key=="JOINTS_0" else 5126,
                             key=="POSITION") for key, rows in attrs.items()}
    primitive = dict(attributes=attributes, indices=store([(i,) for i in indices], "SCALAR", 5123), material=0)
    nodes, binds = [], []
    for name, (parent, pivot) in RIG.items():
        node = dict(name=name)
        if parent:
            node["translation"] = sub(pivot, RIG[parent][1])
            nodes[list(RIG).index(parent)].setdefault("children", []).append(len(nodes))
            x, y, z = pivot
            binds.append((1,0,0,0, 0,1,0,0, 0,0,1,0, -x,-y,-z,1))
        else:
            node.update(mesh=0, skin=0)
        nodes.append(node)
    skin = dict(joints=list(range(1, len(nodes))), skeleton=1, inverseBindMatrices=store(binds, "MAT4"))
    zero = store([(0,)], "SCALAR", bounds=True)
    animations = []
    for name, frames in [("Idle", [0,15,30,45,60]), ("Move", [0,4,8,11,15,19,23,26,30]),
                         ("Action", [0,3,6,9,12,15,18,21,24])]:
        poses = [pose(name, f/frames[-1]) for f in frames[:-1]]
        poses.append(poses[0])
        times = store([(f/30,) for f in frames], "SCALAR", bounds=True)
        samplers, channels = [], []
        for joint, path in poses[0]:
            values = [p[joint, path] for p in poses]
            if all(v == values[0] for v in values):
                values = values[:1]
            output = store(values, "VEC4" if path=="rotation" else "VEC3")
            channels.append(dict(sampler=len(samplers), target=dict(node=list(RIG).index(joint), path=path)))
            samplers.append(dict(input=times if len(values)>1 else zero, output=output, interpolation="LINEAR"))
        animations.append(dict(name=name, channels=channels, samplers=samplers))

    credit = ("Momosuzu Nene by kingBobston "
              "(https://sketchfab.com/3d-models/momosuzu-nene-4e05b1f2fb704a9586756f48e2f539e7), "
              "CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/). "
              "Rig, skin weights and animation clips added by NeneEngine. "
              "Unofficial fan work. Character guidelines: https://hololivepro.com/en/terms/")
    document = dict(asset=dict(version="2.0", generator="NeneEngine", copyright=credit),
                    scene=0, scenes=[dict(nodes=[0])], nodes=nodes, skins=[skin], animations=animations,
                    meshes=[dict(name="Nene", primitives=[primitive])],
                    materials=[dict(name="Super_Nenechi", doubleSided=True, alphaMode="MASK",
                                    pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicFactor=0))],
                    textures=[dict(source=0, sampler=0)], samplers=[dict(magFilter=9728, minFilter=9728)],
                    images=[dict(uri="momosuzu_nene_posed_base_color.png")],
                    buffers=[dict(uri="momosuzu_nene.bin", byteLength=len(data))],
                    bufferViews=views, accessors=accessors)
    (DIRECTORY / "momosuzu_nene.bin").write_bytes(data)
    (DIRECTORY / "momosuzu_nene.gltf").write_text(json.dumps(document, indent=2)+"\n", encoding="utf-8")


if __name__ == "__main__":
    build()
