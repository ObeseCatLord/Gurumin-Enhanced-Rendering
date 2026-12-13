r"""character_model.py - put your own 3D model on a Gurumin character (Parin or anyone with a skinned .it3 model).

  python tools/character_model.py export <template.it3> <out.glb>
      Writes the character as a glTF binary for Blender: the whole skeleton as one armature, every mesh skinned to
      it, and the textures the game files hold in a format Python can read (looked up next to the .it3).

  python tools/character_model.py import <template.it3> <edited.glb|.gltf> <out.it3> [--texture-prefix NAME]
      Builds a new .it3 from the template: its skeleton, animations and skin data stay, its meshes are replaced by the
      meshes of the glTF file. The textures are written as NAME_<n>.iti next to <out.it3>.

Workflow in Blender: import the exported .glb, fit your model to the armature in its rest pose (do not move or
rename bones), parent it to the armature with automatic weights, delete the meshes you replace and export as glTF
(.glb, with skinning, +Y up). Meshes keep their template mesh when their object name starts with that mesh's name
(for example "char02bh.lwo mesh"); any other mesh is split between the template's skinned meshes by its weights.
Template meshes missing from the file are emptied. Needs numpy and Pillow.

The .it3 layout (chunks, VPA2 packs, MAT4 materials, BON2 skins, ExecUnpack packing) is described in gurumin-decomp's
tools/it3_tool.py and decomp/src/model_parse_chunks.cpp.
"""
import base64
import json
import os
import re
import struct
import sys

import numpy as np

VERTEX_FLOATS = 28
VERTEX_SIZE = VERTEX_FLOATS * 4
PACK_HEADER_SIZE = 0x70
MATERIAL_SIZE = 0x180
MATERIAL_TEXTURE = 0x40
MATERIAL_ALPHA_TEXTURE = 0x80
MATERIAL_TEXTURE_SLOT = 0x40
TEXTURE_NAME_MAX = 0x1f
SKIN_NAME_SIZE = 64
PACK_CHUNK_SIZE = 0x7ff0
MAX_UNPACKED_SIZE = 0x3ee100
MAX_PACK_VERTICES = MAX_UNPACKED_SIZE // VERTEX_SIZE
MAX_TEXTURE_SIZE = 1024
MESH_SUFFIX = " mesh"
# A vertex follows at most two bones: their links in floats 20-21 and their weights in floats 24-25 (floats 22-23
# and 26-27 hold other data, zero in Parin's models).
BONES_PER_VERTEX = 2
LINK_FIELD = 20
WEIGHT_FIELD = 24
# A vertex's bone fields hold palette register offsets: 3 registers per matrix, matrix 0 is the mesh's own, so link
# n of the skin is stored as 3 * (n + 1).
REGISTERS_PER_BONE = 3


def stored_link(link):
    return REGISTERS_PER_BONE * (link + 1)


def link_of_stored(value):
    return max(int(round(value)) // REGISTERS_PER_BONE - 1, 0)

# glTF is +Y up, the game +Z up: the exported scene hangs under a node that turns +Z into +Y.
Z_UP_TO_Y_UP = np.array([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0], [0, 0, 0, 1]], dtype=np.float64)


# ---------------------------------------------------------------- ExecUnpack packing

class _BitWriter:
    """Token stream of one ExecUnpack chunk: flag bits in a byte, then in 16-bit words, between the data bytes."""

    def __init__(self):
        self.out = bytearray(b"\0\0")
        self.flag_pos = 1
        self.flag_capacity = 8
        self.flags_used = 0

    def bit(self, value):
        if self.flags_used == self.flag_capacity:
            self.flag_pos = len(self.out)
            self.out += b"\0\0"
            self.flag_capacity = 16
            self.flags_used = 0
        if value:
            byte = self.flag_pos + self.flags_used // 8
            self.out[byte] |= 1 << (self.flags_used % 8)
        self.flags_used += 1

    def bits(self, value, count):
        for shift in range(count - 1, -1, -1):
            self.bit((value >> shift) & 1)

    def literal(self, byte):
        self.bit(0)
        self.out.append(byte)

    def end(self):
        self.bit(1)
        self.bit(1)
        self.bits(0, 5)
        self.out.append(0)


def pack(data):
    """Packs `data` for ExecUnpack as literal bytes only (the game reads it like its own packed arrays)."""
    pieces = [data[i:i + PACK_CHUNK_SIZE] for i in range(0, len(data), PACK_CHUNK_SIZE)] or [b""]
    out = bytearray(struct.pack("<II", len(data), len(pieces)))
    for index, piece in enumerate(pieces):
        writer = _BitWriter()
        for byte in piece:
            writer.literal(byte)
        writer.end()
        out += struct.pack("<H", len(writer.out)) + writer.out
        out.append(1 if index + 1 < len(pieces) else 0)
    return bytes(out)


def unpack(data):
    """ExecUnpack in Python (gurumin-decomp tools/gpack.py)."""
    size, _chunk_count = struct.unpack_from("<II", data, 0)
    pos = 8
    out = bytearray()
    while len(out) < size:
        pos += 2
        block, pos = _unpack_chunk(data, pos, size - len(out))
        out += block
        if len(out) >= size or pos >= len(data):
            break
        more = data[pos]
        pos += 1
        if not more:
            break
    return bytes(out[:size])


def _unpack_chunk(data, pos, out_limit):
    state = {"p": pos + 2, "buf": data[pos + 1], "n": 8}

    def bit():
        if state["n"] == 0:
            state["buf"] = data[state["p"]] | (data[state["p"] + 1] << 8)
            state["p"] += 2
            state["n"] = 16
        value = state["buf"] & 1
        state["buf"] >>= 1
        state["n"] -= 1
        return value

    def bits(count):
        value = 0
        for _ in range(count):
            value = value * 2 + bit()
        return value

    def byte():
        value = data[state["p"]]
        state["p"] += 1
        return value

    out = bytearray()
    while True:
        if bit() == 0:
            out.append(byte())
            continue
        if bit() == 0:
            offset = byte()
        else:
            offset = bits(5) * 256 + byte()
            if offset == 0:
                return bytes(out), state["p"]
            if offset == 1:
                count = bits(4) * 256 + byte() if bit() else bits(4)
                out += bytes([byte()]) * (count + 14)
                continue
        if bit():
            length = 2
        elif bit():
            length = 3
        elif bit():
            length = 4
        elif bit():
            length = 5
        elif bit():
            length = bits(3) + 6
        else:
            length = byte() + 14
        if len(out) + length > out_limit:
            raise ValueError("packed data runs past its size")
        start = len(out) - offset
        for i in range(length):
            out.append(out[start + i])


# ---------------------------------------------------------------- .it3 reading

def read_chunks(data):
    chunks = []
    offset = 0
    while offset + 8 <= len(data):
        tag = data[offset:offset + 4].decode("latin-1")
        size, = struct.unpack_from("<I", data, offset + 4)
        chunks.append([tag, data[offset + 8:offset + 8 + size]])
        offset += 8 + size
    return chunks


def c_string(raw):
    return raw.split(b"\0")[0].decode("cp932", "replace")


def it3_matrix(values):
    """An .it3 matrix (row-major, row vectors) as a column-vector numpy matrix."""
    return np.array(values, dtype=np.float64).reshape(4, 4).T


def read_vpa2(body):
    count, = struct.unpack_from("<I", body, 0)
    offset = 4
    packs = []
    for _ in range(count):
        vertex_count, = struct.unpack_from("<I", body, offset)
        header = body[offset + 4:offset + 4 + PACK_HEADER_SIZE]
        offset += 4 + PACK_HEADER_SIZE
        vertices = b""
        if vertex_count:
            size, = struct.unpack_from("<I", body, offset)
            vertices = unpack(body[offset + 4:offset + 4 + size])
            offset += 4 + size
        _, index_count = struct.unpack_from("<II", body, offset)
        offset += 8
        indices = ()
        if index_count > 0:
            size, = struct.unpack_from("<I", body, offset)
            raw = unpack(body[offset + 4:offset + 4 + size])
            indices = struct.unpack("<%dI" % index_count, raw[:index_count * 4])
            offset += 4 + size
        material, = struct.unpack_from("<i", header, 0x14)
        packs.append({"vertices": np.frombuffer(vertices, dtype="<f4").reshape(-1, VERTEX_FLOATS),
                      "indices": np.array(indices, dtype=np.uint32), "material": material})
    return packs


def read_materials(body):
    count, size = struct.unpack_from("<II", body, 0)
    raw = unpack(body[8:8 + size]) if count else b""
    return [raw[i * MATERIAL_SIZE:(i + 1) * MATERIAL_SIZE] for i in range(count)]


def read_skin(body):
    root_bone = c_string(body[:SKIN_NAME_SIZE])
    count, = struct.unpack_from("<I", body, SKIN_NAME_SIZE)
    size, = struct.unpack_from("<I", body, SKIN_NAME_SIZE + 4)
    names = unpack(body[SKIN_NAME_SIZE + 8:SKIN_NAME_SIZE + 8 + size])
    links = [c_string(names[i * SKIN_NAME_SIZE:(i + 1) * SKIN_NAME_SIZE]) for i in range(count)]
    return {"root": root_bone, "links": links}


class Model:
    """The nodes of an .it3 file with their bind-pose matrices, meshes, materials and skins."""

    def __init__(self, path):
        self.path = path
        self.chunks = read_chunks(open(path, "rb").read())
        self.nodes = []
        node = None
        for tag, body in self.chunks:
            if tag == "INFO":
                node = {"name": c_string(body[:64]), "local": it3_matrix(struct.unpack_from("<16f", body, 64)),
                        "children": [], "packs": [], "materials": [], "skin": None}
                self.nodes.append(node)
            elif node is None:
                continue
            elif tag == "VPA2":
                node["packs"] = read_vpa2(body)
            elif tag == "MAT4":
                node["materials"] = read_materials(body)
            elif tag == "BON2":
                node["skin"] = read_skin(body)
            elif tag == "CHID" and len(body) >= 68:
                count, = struct.unpack_from("<I", body, 64)
                count = min(count, (len(body) - 68) // 64)
                node["children"] = [c_string(body[68 + 64 * i:132 + 64 * i]) for i in range(count)]
        self.by_name = {}
        for node in self.nodes:
            self.by_name.setdefault(node["name"], node)
        self.parent = {}
        for node in self.nodes:
            for child in node["children"]:
                self.parent.setdefault(child, node["name"])
        self.world = {}
        for node in self.nodes:
            self.world[node["name"]] = self._world(node["name"])

    def _world(self, name, depth=0):
        if name in self.world:
            return self.world[name]
        matrix = self.by_name[name]["local"]
        parent = self.parent.get(name)
        if parent in self.by_name and depth < 256:
            matrix = self._world(parent, depth + 1) @ matrix
        return matrix

    def roots(self):
        return [node["name"] for node in self.nodes if node["name"] not in self.parent]

    def mesh_nodes(self):
        return [node for node in self.nodes if any(len(p["vertices"]) for p in node["packs"])]

    def skinned_meshes(self):
        return [node for node in self.mesh_nodes() if node["skin"] and node["skin"]["root"] in self.by_name]

    def mesh_space(self, node):
        """World matrix of the space a mesh's vertices are stored in: its skin's root bone, else the node itself."""
        if node["skin"] and node["skin"]["root"] in self.by_name:
            return self.world[node["skin"]["root"]]
        return self.world[node["name"]]

    def descendants(self, name):
        order, queue = [], list(self.by_name[name]["children"]) if name in self.by_name else []
        while queue:
            child = queue.pop(0)
            if child in self.by_name and child not in order:
                order.append(child)
                queue += self.by_name[child]["children"]
        return order

    def ancestors(self, name):
        chain = []
        while name in self.parent and len(chain) < 256:
            name = self.parent[name]
            chain.append(name)
        return chain


# ---------------------------------------------------------------- textures

def pillow():
    """Pillow is only needed for textures (Blender's Python, which runs blender_fit_character.py, lacks it)."""
    from PIL import Image
    return Image


def read_iti(path):
    """Decodes the .iti types that keep raw pixels (0, 1, 888, 889); None for the packed 666/667 types.
    Types 0 and 1 store blue first (the game's drill3.iti is gold read that way); the raw copy after the JPEG of
    types 888 and 889 is red first, like the JPEG."""
    Image = pillow()
    data = open(path, "rb").read()
    kind, width, height = struct.unpack_from("<III", data, 0)
    offset = 12
    pixels = width * height * 3
    if kind in (888, 889):
        size, = struct.unpack_from("<I", data, offset)
        offset += 4 + size
        if kind == 889:
            size, = struct.unpack_from("<I", data, offset)
            offset += 4 + size
    elif kind not in (0, 1):
        return None
    image = Image.frombytes("RGB", (width, height), data[offset:offset + pixels], "raw",
                            "BGR" if kind in (0, 1) else "RGB")
    if kind in (1, 889):
        alpha = Image.frombytes("RGB", (width, height), data[offset + pixels:offset + 2 * pixels]).getchannel("R")
        image = image.convert("RGBA")
        image.putalpha(alpha)
    return image


def write_iti(image, path):
    has_alpha = image.mode in ("RGBA", "LA", "PA") or "transparency" in image.info
    image = image.convert("RGBA" if has_alpha else "RGB")
    width, height = image.size
    out = struct.pack("<III", 1 if has_alpha else 0, width, height) + image.convert("RGB").tobytes("raw", "BGR")
    if has_alpha:
        out += image.getchannel("A").convert("RGB").tobytes()
    open(path, "wb").write(out)


def power_of_two_size(image):
    def fit(value):
        size = 1
        while size < value and size < MAX_TEXTURE_SIZE:
            size *= 2
        return size
    width, height = image.size
    target = (fit(width), fit(height))
    return image if target == image.size else image.resize(target, pillow().LANCZOS)


def find_texture(template_path, name):
    folder = os.path.dirname(os.path.abspath(template_path))
    for candidate in (os.path.join(folder, name + ".iti"), os.path.join(folder, name)):
        if os.path.isfile(candidate):
            return candidate
    return None


# ---------------------------------------------------------------- glTF writing

class GlbWriter:
    def __init__(self):
        self.json = {"asset": {"version": "2.0", "generator": "Gurumin character_model.py"},
                     "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "skins": [],
                     "materials": [], "textures": [], "images": [], "samplers": [{}],
                     "accessors": [], "bufferViews": [], "buffers": [{"byteLength": 0}]}
        self.binary = bytearray()

    def view(self, data, target=None):
        while len(self.binary) % 4:
            self.binary.append(0)
        view = {"buffer": 0, "byteOffset": len(self.binary), "byteLength": len(data)}
        if target:
            view["target"] = target
        self.binary += data
        self.json["bufferViews"].append(view)
        return len(self.json["bufferViews"]) - 1

    def accessor(self, array, kind, component, target=None, bounds=False):
        array = np.ascontiguousarray(array)
        accessor = {"bufferView": self.view(array.tobytes(), target), "componentType": component,
                    "count": len(array), "type": kind}
        if bounds:
            accessor["min"] = array.min(axis=0).tolist()
            accessor["max"] = array.max(axis=0).tolist()
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def node(self, entry):
        self.json["nodes"].append(entry)
        return len(self.json["nodes"]) - 1

    def save(self, path):
        for key in ("textures", "images", "materials", "skins", "meshes"):
            if not self.json[key]:
                del self.json[key]
        if "textures" not in self.json:
            del self.json["samplers"]
        while len(self.binary) % 4:
            self.binary.append(0)
        self.json["buffers"][0]["byteLength"] = len(self.binary)
        text = json.dumps(self.json, ensure_ascii=False).encode("utf-8")
        text += b" " * (-len(text) % 4)
        total = 12 + 8 + len(text) + 8 + len(self.binary)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total))
            f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
            f.write(struct.pack("<II", len(self.binary), 0x004E4942) + self.binary)


def gltf_matrix(matrix):
    return [float(v) for v in matrix.T.reshape(-1)]


def export_model(template_path, out_path, textures=True):
    model = Model(template_path)
    glb = GlbWriter()
    joint_index = {}
    for node in model.nodes:
        joint_index[node["name"]] = glb.node({"name": node["name"], "matrix": gltf_matrix(node["local"])})
    for node in model.nodes:
        children = [joint_index[c] for c in node["children"] if c in joint_index]
        if children:
            glb.json["nodes"][joint_index[node["name"]]]["children"] = children
    joints = [joint_index[node["name"]] for node in model.nodes]
    inverse_binds = np.array([np.linalg.inv(model.world[node["name"]]).T for node in model.nodes], dtype=np.float32)
    glb.json["skins"].append({"joints": joints, "inverseBindMatrices": glb.accessor(
        inverse_binds.reshape(-1, 16), "MAT4", 5126), "skeleton": joint_index[model.roots()[0]]})

    material_index = {}
    missing_textures = set()

    def material_for(record):
        texture = c_string(record[MATERIAL_TEXTURE:MATERIAL_TEXTURE + MATERIAL_TEXTURE_SLOT])
        if texture in material_index:
            return material_index[texture]
        entry = {"name": texture or "untextured", "pbrMetallicRoughness": {"metallicFactor": 0.0}}
        path = find_texture(template_path, texture) if texture and textures else None
        image = read_iti(path) if path else None
        if image is not None:
            import io
            png = io.BytesIO()
            image.save(png, "PNG")
            glb.json["images"].append({"name": texture, "mimeType": "image/png", "bufferView": glb.view(png.getvalue())})
            glb.json["textures"].append({"source": len(glb.json["images"]) - 1, "sampler": 0})
            entry["pbrMetallicRoughness"]["baseColorTexture"] = {"index": len(glb.json["textures"]) - 1}
            if image.mode == "RGBA":
                entry["alphaMode"] = "MASK"
        elif texture and textures:
            missing_textures.add(texture)
        glb.json["materials"].append(entry)
        material_index[texture] = len(glb.json["materials"]) - 1
        return material_index[texture]

    mesh_parent = glb.node({"name": "meshes", "children": []})
    for node in model.mesh_nodes():
        links = [model.by_name[name] for name in node["skin"]["links"]] if node["skin"] else []
        space = model.mesh_space(node)
        primitives = []
        for k, pack_data in enumerate(node["packs"]):
            vertices = pack_data["vertices"].astype(np.float64)
            if not len(vertices):
                continue
            positions = (space[:3, :3] @ vertices[:, 0:3].T).T + space[:3, 3]
            normals = (space[:3, :3] @ vertices[:, 4:7].T).T
            lengths = np.linalg.norm(normals, axis=1, keepdims=True)
            normals = np.where(lengths > 0, normals / np.maximum(lengths, 1e-12), [0, 0, 1])
            if links:
                local_joints = np.zeros((len(vertices), 4), dtype=int)
                weights = np.zeros((len(vertices), 4))
                local_joints[:, :BONES_PER_VERTEX] = np.clip(np.vectorize(link_of_stored)(
                    vertices[:, LINK_FIELD:LINK_FIELD + BONES_PER_VERTEX]), 0, len(links) - 1)
                weights[:, :BONES_PER_VERTEX] = vertices[:, WEIGHT_FIELD:WEIGHT_FIELD + BONES_PER_VERTEX]
                joint_ids = np.vectorize(lambda i: model.nodes.index(links[i]))(local_joints)
            else:
                joint_ids = np.zeros((len(vertices), 4), dtype=int)
                joint_ids[:, 0] = model.nodes.index(node)
                weights = np.zeros((len(vertices), 4))
                weights[:, 0] = 1
            sums = weights.sum(axis=1, keepdims=True)
            weights = np.where(sums > 0, weights / np.maximum(sums, 1e-12), [1, 0, 0, 0])
            records = node["materials"]
            record = records[pack_data["material"]] if 0 <= pack_data["material"] < len(records) else (
                records[min(k, len(records) - 1)] if records else bytes(MATERIAL_SIZE))
            primitives.append({"attributes": {
                "POSITION": glb.accessor(positions.astype(np.float32), "VEC3", 5126, 34962, bounds=True),
                "NORMAL": glb.accessor(normals.astype(np.float32), "VEC3", 5126, 34962),
                "TEXCOORD_0": glb.accessor(vertices[:, 12:14].astype(np.float32), "VEC2", 5126, 34962),
                "JOINTS_0": glb.accessor(joint_ids.astype(np.uint16), "VEC4", 5123, 34962),
                "WEIGHTS_0": glb.accessor(weights.astype(np.float32), "VEC4", 5126, 34962)},
                "indices": glb.accessor(pack_data["indices"].astype(np.uint32), "SCALAR", 5125, 34963),
                "material": material_for(record)})
        if primitives:
            glb.json["meshes"].append({"name": node["name"] + MESH_SUFFIX, "primitives": primitives})
            glb.json["nodes"][mesh_parent]["children"].append(glb.node(
                {"name": node["name"] + MESH_SUFFIX, "mesh": len(glb.json["meshes"]) - 1, "skin": 0}))
    top = glb.node({"name": os.path.splitext(os.path.basename(template_path))[0],
                    "matrix": gltf_matrix(Z_UP_TO_Y_UP),
                    "children": [joint_index[name] for name in model.roots()] + [mesh_parent]})
    glb.json["scenes"][0]["nodes"] = [top]
    glb.save(out_path)
    print("wrote %s: %d nodes, %d meshes" % (out_path, len(model.nodes), len(glb.json.get("meshes", []))))
    if missing_textures:
        print("textures left out (not found or packed in a format only the game decodes):",
              ", ".join(sorted(missing_textures)))


# ---------------------------------------------------------------- glTF reading

COMPONENT_TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
TYPE_SIZES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Gltf:
    def __init__(self, path):
        self.folder = os.path.dirname(os.path.abspath(path))
        data = open(path, "rb").read()
        self.binary = b""
        if data[:4] == b"glTF":
            offset = 12
            while offset < len(data):
                length, kind = struct.unpack_from("<II", data, offset)
                body = data[offset + 8:offset + 8 + length]
                if kind == 0x4E4F534A:
                    self.json = json.loads(body.decode("utf-8"))
                elif kind == 0x004E4942:
                    self.binary = body
                offset += 8 + length
        else:
            self.json = json.loads(data.decode("utf-8"))
        self.buffers = [self._buffer(b) for b in self.json.get("buffers", [])]
        self.nodes = self.json.get("nodes", [])
        self.parent = {}
        for index, node in enumerate(self.nodes):
            for child in node.get("children", []):
                self.parent[child] = index
        self.world = [None] * len(self.nodes)
        for index in range(len(self.nodes)):
            self._world(index)

    def _uri(self, uri):
        if uri.startswith("data:"):
            return base64.b64decode(uri.split(",", 1)[1])
        from urllib.parse import unquote
        return open(os.path.join(self.folder, unquote(uri)), "rb").read()

    def _buffer(self, entry):
        return self._uri(entry["uri"]) if "uri" in entry else self.binary

    def view_bytes(self, index):
        view = self.json["bufferViews"][index]
        start = view.get("byteOffset", 0)
        return self.buffers[view["buffer"]][start:start + view["byteLength"]], view.get("byteStride")

    def accessor(self, index):
        accessor = self.json["accessors"][index]
        dtype = np.dtype(COMPONENT_TYPES[accessor["componentType"]]).newbyteorder("<")
        width = TYPE_SIZES[accessor["type"]]
        count = accessor["count"]
        if "bufferView" not in accessor:
            values = np.zeros((count, width), dtype=dtype)
        else:
            raw, stride = self.view_bytes(accessor["bufferView"])
            offset = accessor.get("byteOffset", 0)
            item = dtype.itemsize * width
            stride = stride or item
            rows = [np.frombuffer(raw, dtype=dtype, count=width, offset=offset + i * stride) for i in range(count)] \
                if stride != item else [np.frombuffer(raw, dtype=dtype, count=count * width, offset=offset)]
            values = np.concatenate(rows).reshape(count, width).copy()
        if "sparse" in accessor:
            sparse = accessor["sparse"]
            indices_info, values_info = sparse["indices"], sparse["values"]
            raw, _ = self.view_bytes(indices_info["bufferView"])
            positions = np.frombuffer(raw, dtype=COMPONENT_TYPES[indices_info["componentType"]],
                                      count=sparse["count"], offset=indices_info.get("byteOffset", 0))
            raw, _ = self.view_bytes(values_info["bufferView"])
            replacement = np.frombuffer(raw, dtype=dtype, count=sparse["count"] * width,
                                        offset=values_info.get("byteOffset", 0)).reshape(-1, width)
            values[positions] = replacement
        if accessor.get("normalized") and dtype.kind in "iu":
            values = values.astype(np.float64) / np.iinfo(dtype).max
        return values

    def _local(self, node):
        if "matrix" in node:
            return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
        tx, ty, tz = node.get("translation", [0, 0, 0])
        x, y, z, w = node.get("rotation", [0, 0, 0, 1])
        sx, sy, sz = node.get("scale", [1, 1, 1])
        rotation = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                             [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                             [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        matrix = np.identity(4)
        matrix[:3, :3] = rotation * [sx, sy, sz]
        matrix[:3, 3] = [tx, ty, tz]
        return matrix

    def _world(self, index):
        if self.world[index] is None:
            local = self._local(self.nodes[index])
            parent = self.parent.get(index)
            self.world[index] = local if parent is None else self._world(parent) @ local
        return self.world[index]

    def image(self, texture_index):
        texture = self.json["textures"][texture_index]
        source = texture.get("source")
        if source is None:
            return None
        entry = self.json["images"][source]
        import io
        raw = self.view_bytes(entry["bufferView"])[0] if "bufferView" in entry else self._uri(entry["uri"])
        return pillow().open(io.BytesIO(raw))


def node_base_name(name):
    """Blender adds ".001" to repeated names; template names never end like that."""
    return re.sub(r"\.\d{3}$", "", name or "")


# ---------------------------------------------------------------- importing

def skinned_rest_positions(gltf, mesh_node_index, primitive):
    """Rest-pose positions and normals of a primitive in the glTF world, with its joints and weights."""
    attributes = primitive["attributes"]
    positions = gltf.accessor(attributes["POSITION"]).astype(np.float64)
    normals = gltf.accessor(attributes["NORMAL"]).astype(np.float64) if "NORMAL" in attributes else None
    node = gltf.nodes[mesh_node_index]
    skin = gltf.json["skins"][node["skin"]] if "skin" in node else None
    if skin is None or "JOINTS_0" not in attributes:
        world = gltf.world[mesh_node_index]
        return (positions @ world[:3, :3].T + world[:3, 3],
                None if normals is None else normals @ world[:3, :3].T, None, None)
    joints = gltf.accessor(attributes["JOINTS_0"]).astype(int)
    weights = gltf.accessor(attributes["WEIGHTS_0"]).astype(np.float64)
    if "JOINTS_1" in attributes and "WEIGHTS_1" in attributes:
        joints = np.concatenate([joints, gltf.accessor(attributes["JOINTS_1"]).astype(int)], axis=1)
        weights = np.concatenate([weights, gltf.accessor(attributes["WEIGHTS_1"]).astype(np.float64)], axis=1)
    joint_nodes = skin["joints"]
    if "inverseBindMatrices" in skin:
        inverse_binds = gltf.accessor(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
    else:
        inverse_binds = np.array([np.identity(4)] * len(joint_nodes))
    skin_matrices = np.array([gltf.world[joint_nodes[j]] @ inverse_binds[j] for j in range(len(joint_nodes))])
    sums = weights.sum(axis=1, keepdims=True)
    weights = np.where(sums > 0, weights / np.maximum(sums, 1e-12), 0)
    blended = np.einsum("vk,vkij->vij", weights, skin_matrices[joints])
    world_positions = np.einsum("vij,vj->vi", blended[:, :3, :3], positions) + blended[:, :3, 3]
    world_normals = None if normals is None else np.einsum("vij,vj->vi", blended[:, :3, :3], normals)
    joint_names = [node_base_name(gltf.nodes[joint_nodes[j]].get("name")) for j in range(len(joint_nodes))]
    return world_positions, world_normals, [[joint_names[j] for j in row] for row in joints], weights


class BoneRouter:
    """Finds, for any bone name, the template mesh whose skin links it and the link index to use."""

    def __init__(self, model):
        self.model = model
        self.meshes = model.skinned_meshes()
        self.link_owner = {}
        for mesh in self.meshes:
            for index, name in enumerate(mesh["skin"]["links"]):
                self.link_owner.setdefault(name, (mesh["name"], index))
        self.cache = {}

    def owner(self, bone):
        """(mesh name, link index) for a bone: the bone itself, else its nearest linked descendant, else ancestor."""
        if bone in self.cache:
            return self.cache[bone]
        found = self.link_owner.get(bone)
        if found is None and bone in self.model.by_name:
            for candidate in self.model.descendants(bone) + self.model.ancestors(bone):
                if candidate in self.link_owner:
                    found = self.link_owner[candidate]
                    break
        self.cache[bone] = found
        return found

    def link_in_mesh(self, bone, mesh):
        """Link index of `bone` in `mesh`'s skin, using its closest relative linked there (else link 0)."""
        links = mesh["skin"]["links"]
        if bone in links:
            return links.index(bone)
        if bone in self.model.by_name:
            for candidate in self.model.ancestors(bone) + self.model.descendants(bone):
                if candidate in links:
                    return links.index(candidate)
        return 0


class MeshBuilder:
    """Collects the new vertices, triangles and materials of one template mesh node."""

    def __init__(self, node):
        self.node = node
        self.packs = {}

    def add(self, material, vertices, triangles):
        pack_data = self.packs.setdefault(material, {"vertices": [], "triangles": [], "count": 0})
        pack_data["vertices"].append(vertices)
        pack_data["triangles"].append(triangles + pack_data["count"])
        pack_data["count"] += len(vertices)


def game_vertices(positions, normals, uvs, colours, links, weights):
    vertices = np.zeros((len(positions), VERTEX_FLOATS), dtype=np.float32)
    vertices[:, 0:3] = positions
    vertices[:, 3] = 1
    vertices[:, 4:7] = normals
    vertices[:, 7] = 1
    vertices[:, 8:12] = colours
    vertices[:, 12:14] = uvs
    vertices[:, 19] = 1
    vertices[:, LINK_FIELD:LINK_FIELD + BONES_PER_VERTEX] = links
    vertices[:, WEIGHT_FIELD:WEIGHT_FIELD + BONES_PER_VERTEX] = weights
    return vertices


def strongest_bones(links, weights):
    """Keeps the BONES_PER_VERTEX heaviest influences of each vertex (merging repeats of a link), renormalised."""
    out_links = np.zeros((len(links), BONES_PER_VERTEX), dtype=np.float32)
    out_weights = np.zeros((len(links), BONES_PER_VERTEX), dtype=np.float32)
    for v in range(len(links)):
        merged = {}
        for link, weight in zip(links[v], weights[v]):
            if weight > 0:
                merged[link] = merged.get(link, 0) + weight
        best = sorted(merged.items(), key=lambda item: -item[1])[:BONES_PER_VERTEX] or [(0, 1.0)]
        total = sum(w for _, w in best)
        for k, (link, weight) in enumerate(best):
            out_links[v, k] = stored_link(link)
            out_weights[v, k] = weight / total
    return out_links, out_weights


def import_model(template_path, gltf_path, out_path, texture_prefix):
    model = Model(template_path)
    gltf = Gltf(gltf_path)
    router = BoneRouter(model)
    builders = {node["name"]: MeshBuilder(node) for node in model.mesh_nodes()}
    gltf_node_by_name = {}
    for index, node in enumerate(gltf.nodes):
        gltf_node_by_name.setdefault(node_base_name(node.get("name")), index)
    materials = []
    material_of_gltf = {}
    notes = []

    def material_index(gltf_material):
        if gltf_material not in material_of_gltf:
            material_of_gltf[gltf_material] = len(materials)
            materials.append(gltf_material)
        return material_of_gltf[gltf_material]

    def template_mesh_for(name):
        for mesh_name in sorted(builders, key=len, reverse=True):
            if name == mesh_name or name.startswith(mesh_name + MESH_SUFFIX) or name.startswith(mesh_name + " "):
                return mesh_name
        return None

    def mesh_space_from_gltf(node):
        """The template mesh's vertex space as a glTF world matrix (its root bone or node in the edited file)."""
        anchor = node["skin"]["root"] if node["skin"] and node["skin"]["root"] in model.by_name else node["name"]
        if anchor not in gltf_node_by_name:
            raise SystemExit("the glTF file has no bone or node named %r; keep the exported armature" % anchor)
        return gltf.world[gltf_node_by_name[anchor]]

    for index, node in enumerate(gltf.nodes):
        if "mesh" not in node:
            continue
        name = node_base_name(node.get("name") or gltf.json["meshes"][node["mesh"]].get("name"))
        fixed_target = template_mesh_for(name)
        for primitive in gltf.json["meshes"][node["mesh"]]["primitives"]:
            if primitive.get("mode", 4) != 4:
                notes.append("%s: only triangle meshes are read; a primitive was left out" % name)
                continue
            positions, normals, bones, weights = skinned_rest_positions(gltf, index, primitive)
            count = len(positions)
            attributes = primitive["attributes"]
            uvs = gltf.accessor(attributes["TEXCOORD_0"]) if "TEXCOORD_0" in attributes else np.zeros((count, 2))
            colours = np.ones((count, 4))
            if "COLOR_0" in attributes:
                colour = gltf.accessor(attributes["COLOR_0"]).astype(np.float64)
                colours[:, :colour.shape[1]] = colour
            if normals is None:
                normals = np.tile([0.0, 0.0, 1.0], (count, 1))
            indices = gltf.accessor(primitive["indices"]).reshape(-1) if "indices" in primitive else np.arange(count)
            triangles = indices[:len(indices) // 3 * 3].reshape(-1, 3)
            material = material_index(primitive.get("material"))

            if fixed_target is not None and not builders[fixed_target].node["skin"]:
                target_of_vertex = [fixed_target] * count
            elif fixed_target is not None:
                target_of_vertex = [fixed_target] * count
            elif bones is None:
                notes.append("%s is not skinned; parent it to the armature with weights" % name)
                continue
            else:
                target_of_vertex = []
                for v in range(count):
                    votes = {}
                    for bone, weight in zip(bones[v], weights[v]):
                        owner = router.owner(bone)
                        if owner and weight > 0:
                            votes[owner[0]] = votes.get(owner[0], 0) + weight
                    target_of_vertex.append(max(votes, key=votes.get) if votes else router.meshes[0]["name"])
            for target in sorted(set(target_of_vertex)):
                # A triangle goes to the mesh most of its corners belong to; shared corners are copied.
                chosen = [t for t in triangles if sum(target_of_vertex[i] == target for i in t) >= 2 or
                          (len(set(target_of_vertex[i] for i in t)) == 3 and target_of_vertex[t[0]] == target)]
                if not chosen:
                    continue
                chosen = np.array(chosen)
                used = np.unique(chosen)
                remap = np.full(count, -1, dtype=np.int64)
                remap[used] = np.arange(len(used))
                builder = builders[target]
                space = np.linalg.inv(mesh_space_from_gltf(builder.node))
                local_positions = positions[used] @ space[:3, :3].T + space[:3, 3]
                local_normals = normals[used] @ space[:3, :3].T
                lengths = np.linalg.norm(local_normals, axis=1, keepdims=True)
                local_normals = np.where(lengths > 0, local_normals / np.maximum(lengths, 1e-12), [0, 0, 1])
                if builder.node["skin"]:
                    if bones is None:
                        anchor = builder.node["skin"]["root"]
                        links = [[router.link_in_mesh(anchor, builder.node)] * 4 for _ in used]
                        vertex_weights = [[1, 0, 0, 0] for _ in used]
                    else:
                        links = [[router.link_in_mesh(b, builder.node) for b in bones[v]] for v in used]
                        vertex_weights = [list(weights[v]) for v in used]
                    links, vertex_weights = strongest_bones(links, vertex_weights)
                else:
                    links = np.zeros((len(used), BONES_PER_VERTEX))
                    vertex_weights = np.tile([1.0, 0.0], (len(used), 1))
                builder.add(material, game_vertices(local_positions, local_normals, uvs[used], colours[used],
                                                    links, vertex_weights), remap[chosen])

    out_folder = os.path.dirname(os.path.abspath(out_path))
    material_records = make_material_records(model, gltf, materials, out_folder, texture_prefix, notes)
    replacements = {}
    for name, builder in builders.items():
        replacements[name] = build_mesh_chunks(builder, material_records)
    write_it3(model, replacements, out_path)
    for name, builder in builders.items():
        triangles = sum(sum(len(t) for t in p["triangles"]) for p in builder.packs.values())
        vertices = sum(p["count"] for p in builder.packs.values())
        print("  %-24s %s" % (name, "%d vertices, %d triangles" % (vertices, triangles) if vertices else "emptied"))
    for note in notes:
        print("note:", note)
    print("wrote", out_path)


def exported_material_name(record):
    """The glTF material name export_model gives a material record: its texture name."""
    return c_string(record[MATERIAL_TEXTURE:MATERIAL_TEXTURE + MATERIAL_TEXTURE_SLOT]) or "untextured"


def template_material_records(model):
    records = {}
    for node in model.nodes:
        for record in node["materials"]:
            records.setdefault(exported_material_name(record), record)
    return records


def make_material_records(model, gltf, materials, folder, prefix, notes):
    """One game material record per glTF material: the template's own record when the material still has the name
    export_model gave it, else a new record whose texture is written as <prefix>_<n>.iti."""
    template_records = template_material_records(model)
    plain = next(iter(template_records.values()), bytes(MATERIAL_SIZE))
    records = []
    for k, gltf_material in enumerate(materials):
        entry = gltf.json["materials"][gltf_material] if gltf_material is not None else {}
        name = node_base_name(entry.get("name"))
        if name in template_records:
            records.append((name, template_records[name]))
            continue
        texture = entry.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        image = gltf.image(texture["index"]) if texture else None
        texture_name = ""
        if image is not None:
            texture_name = ("%s_%d" % (prefix, k))[:TEXTURE_NAME_MAX]
            write_iti(power_of_two_size(image), os.path.join(folder, texture_name + ".iti"))
        else:
            notes.append("material %r has no base colour texture; it is drawn white" % (name or k))
        records.append((None, material_record(plain, texture_name)))
    return records


def material_record(template_record, texture):
    record = bytearray(template_record)
    record[0:MATERIAL_TEXTURE] = bytes(MATERIAL_TEXTURE)
    label = ("imported " + texture).encode("ascii", "replace")[:MATERIAL_TEXTURE - 1]
    record[0:len(label)] = label
    for slot in range(4):
        start = MATERIAL_TEXTURE + slot * MATERIAL_TEXTURE_SLOT
        record[start:start + MATERIAL_TEXTURE_SLOT] = bytes(MATERIAL_TEXTURE_SLOT)
    encoded = (texture or "white").encode("ascii")[:TEXTURE_NAME_MAX]
    record[MATERIAL_TEXTURE:MATERIAL_TEXTURE + len(encoded)] = encoded
    return bytes(record)


def pack_header(vertices, material):
    header = bytearray(PACK_HEADER_SIZE)
    low = vertices[:, 0:3].min(axis=0)
    high = vertices[:, 0:3].max(axis=0)
    centre = (low + high) / 2
    struct.pack_into("<3ff", header, 0, *centre, 0.0)
    struct.pack_into("<iiii", header, 0x10, 0, material, 0, len(vertices))
    struct.pack_into("<4f4f", header, 0x20, *low, 1.0, *high, 1.0)
    return bytes(header)


def pack_body(vertices, indices, material):
    body = struct.pack("<I", len(vertices)) + pack_header(vertices, material)
    raw = pack(np.ascontiguousarray(vertices, dtype="<f4").tobytes())
    body += struct.pack("<I", len(raw)) + raw
    body += struct.pack("<II", len(indices), len(indices))
    raw = pack(np.ascontiguousarray(indices, dtype="<u4").tobytes())
    body += struct.pack("<I", len(raw)) + raw
    return body


def split_large_pack(vertices, triangles):
    """Splits a pack into pieces of at most MAX_PACK_VERTICES vertices (the game unpacks up to 4.1 MB at once)."""
    if len(vertices) <= MAX_PACK_VERTICES:
        return [(vertices, triangles)]
    pieces, current = [], []
    used = {}
    for triangle in triangles:
        new = [i for i in dict.fromkeys(triangle.tolist()) if i not in used]
        if len(used) + len(new) > MAX_PACK_VERTICES:
            pieces.append((used, current))
            used, current = {}, []
            new = list(dict.fromkeys(triangle.tolist()))
        for i in new:
            used[i] = len(used)
        current.append([used[i] for i in triangle.tolist()])
    pieces.append((used, current))
    return [(vertices[list(order)], np.array(tris, dtype=np.uint32)) for order, tris in pieces]


def build_mesh_chunks(builder, material_records):
    """New VPA2 and MAT4 chunk bodies for a template mesh node (a single hidden triangle when it is emptied)."""
    plain = builder.node["materials"][0] if builder.node["materials"] else bytes(MATERIAL_SIZE)
    packs, records = [], []
    for material in sorted(builder.packs):
        pack_data = builder.packs[material]
        vertices = np.concatenate(pack_data["vertices"])
        triangles = np.concatenate(pack_data["triangles"]).astype(np.uint32)
        for piece_vertices, piece_triangles in split_large_pack(vertices, triangles):
            template_name, record = material_records[material]
            own = [r for r in builder.node["materials"] if exported_material_name(r) == template_name]
            records.append(own[0] if own else record)
            packs.append((piece_vertices, piece_triangles.reshape(-1)))
    if not packs:
        empty = game_vertices(np.zeros((3, 3)), np.tile([0, 0, 1.0], (3, 1)), np.zeros((3, 2)), np.zeros((3, 4)),
                              np.zeros((3, BONES_PER_VERTEX)), np.tile([1.0, 0.0], (3, 1)))
        packs.append((empty, np.array([0, 1, 2], dtype=np.uint32)))
        records.append(material_record(plain, ""))
    vpa2 = struct.pack("<I", len(packs)) + b"".join(
        pack_body(vertices, indices, k) for k, (vertices, indices) in enumerate(packs))
    raw = pack(b"".join(records))
    mat4 = struct.pack("<II", len(records), len(raw)) + raw
    return {"VPA2": vpa2, "MAT4": mat4}


def write_it3(model, replacements, out_path):
    out = bytearray()
    node = None
    for tag, body in model.chunks:
        if tag == "INFO":
            node = c_string(body[:64])
        if node in replacements and tag in replacements[node]:
            body = replacements[node][tag]
        out += tag.encode("latin-1") + struct.pack("<I", len(body)) + body
    open(out_path, "wb").write(out)


def main(argv):
    if len(argv) >= 3 and argv[0] == "export":
        export_model(argv[1], argv[2])
    elif len(argv) >= 4 and argv[0] == "import":
        prefix = os.path.splitext(os.path.basename(argv[3]))[0] + "_tex"
        if "--texture-prefix" in argv:
            prefix = argv[argv.index("--texture-prefix") + 1]
        import_model(argv[1], argv[2], argv[3], prefix)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
