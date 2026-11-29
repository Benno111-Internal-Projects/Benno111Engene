#!/usr/bin/env python3
"""Convert triangulatable, static Wavefront assets to raylib-compatible GLB."""
import argparse
import json
import math
from pathlib import Path
import struct
import tempfile


TARGETS = {"windows": 65535, "linux": 65535, "android": 16384, "ios": 16384}


def records(path):
    for number, line in enumerate(path.read_text(encoding="utf-8-sig").splitlines(), 1):
        fields = line.partition("#")[0].split(maxsplit=1)
        if fields:
            yield number, fields[0], fields[1] if len(fields) == 2 else ""


def vector(value, size):
    result = tuple(map(float, value.split()))
    if len(result) != size or not all(map(math.isfinite, result)):
        raise ValueError(f"expected {size} finite components")
    return result


def dependency(directory, name):
    path = (directory / name).resolve()
    if not path.is_relative_to(directory.resolve()):
        raise ValueError(f"asset dependency escapes its directory: {name}")
    return path


def read_materials(path):
    materials = {}
    current = None
    for number, key, value in records(path):
        try:
            if key == "newmtl" and value:
                current = materials.setdefault(value, {})
            elif current is not None and key == "Kd":
                rgb = vector(value, 3)
                if not all(0 <= component <= 1 for component in rgb):
                    raise ValueError("diffuse color is outside [0, 1]")
                current["baseColorFactor"] = (*rgb, 1)
            elif current is not None and key == "map_Kd":
                current["texture"] = dependency(path.parent, value)
            else:
                raise ValueError(f"unsupported material directive {key}")
        except ValueError as error:
            raise ValueError(f"{path}:{number}: {error}") from error
    return materials


def corner(token, arrays):
    fields = token.split("/")
    if len(fields) > 3 or not fields[0]:
        raise ValueError(f"invalid face corner {token}")
    values = [None, None, None]
    for index, field in enumerate(fields):
        if field:
            size = len(arrays[index])
            offset = int(field)
            if offset == 0 or not -size <= offset <= size:
                raise ValueError(f"face index out of bounds: {field}")
            values[index] = arrays[index][offset - 1 if offset > 0 else offset]
    return values


def face_normal(a, b, c):
    x, y, z = (b[i] - a[i] for i in range(3))
    u, v, w = (c[i] - a[i] for i in range(3))
    normal = (y*w - z*v, z*u - x*w, x*v - y*u)
    length = math.hypot(*normal)
    return tuple(component / length for component in normal) if length else (0, 1, 0)


def read_obj(path, limit):
    arrays = ([], [], [])
    materials = {}
    batches = []
    vertices, indices, lookup = [], [], {}
    material = None

    def flush():
        nonlocal vertices, indices, lookup
        if indices:
            batches.append((material, vertices, indices))
            vertices, indices, lookup = [], [], {}

    for number, key, value in records(path):
        try:
            if key == "v":
                arrays[0].append(vector(value, 3))
            elif key == "vt":
                u, v = vector(value, 2)
                arrays[1].append((u, 1 - v))
            elif key == "vn":
                arrays[2].append(vector(value, 3))
            elif key == "mtllib":
                materials.update(read_materials(dependency(path.parent, value)))
            elif key == "usemtl":
                if value != material:
                    flush()
                    material = value
            elif key in ("o", "g", "s"):
                # Groups do not change rendering. Explicit normals preserve authored smoothing.
                continue
            elif key == "f":
                corners = [corner(token, arrays) for token in value.split()]
                if len(corners) < 3:
                    raise ValueError("face has fewer than three corners")
                for index in range(1, len(corners) - 1):
                    triangle = (corners[0], corners[index], corners[index + 1])
                    normal = None
                    if any(point[2] is None for point in triangle):
                        normal = face_normal(*(point[0] for point in triangle))
                    packed = [(position, uv or (0, 0), supplied or normal)
                              for position, uv, supplied in triangle]
                    new_vertices = sum(vertex not in lookup for vertex in set(packed))
                    if len(vertices) + new_vertices > limit:
                        flush()
                    for vertex in packed:
                        if vertex not in lookup:
                            lookup[vertex] = len(vertices)
                            vertices.append(vertex)
                        indices.append(lookup[vertex])
            else:
                raise ValueError(f"unsupported OBJ directive {key}")
        except ValueError as error:
            raise ValueError(f"{path}:{number}: {error}") from error
    flush()
    if not batches:
        raise ValueError(f"{path}: model contains no triangles")
    for name, _, _ in batches:
        if name is not None and name not in materials:
            raise ValueError(f"{path}: unknown material {name}")
    return materials, batches


def convert_model(source, target):
    """Return GLB bytes for one static OBJ and a named build target."""
    materials, batches = read_obj(Path(source), TARGETS[target])
    gltf = {
        "asset": {"version": "2.0", "generator": "Benno111Engene", "extras": {"target": target}},
        "bufferViews": [], "accessors": [], "materials": [],
        "scenes": [{"nodes": [0]}], "scene": 0, "nodes": [{"mesh": 0}],
        "meshes": [{"primitives": []}],
    }
    binary = bytearray()

    def view(data, binding=None):
        binary.extend(bytes(-len(binary) % 4))
        info = {"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)}
        if binding:
            info["target"] = binding
        binary.extend(data)
        gltf["bufferViews"].append(info)
        return len(gltf["bufferViews"]) - 1

    def accessor(values, fmt, component, shape, binding, **bounds):
        data = struct.Struct("<" + fmt)
        gltf["accessors"].append({
            "bufferView": view(b"".join(data.pack(*value) for value in values), binding),
            "componentType": component, "count": len(values), "type": shape, **bounds,
        })
        return len(gltf["accessors"]) - 1

    material_ids, texture_ids = {}, {}
    for name, vertices, indices in batches:
        if name not in material_ids:
            surface = materials.get(name, {})
            pbr = {"metallicFactor": 0, "roughnessFactor": 1}
            image = surface.get("texture")
            if image is not None:
                if image not in texture_ids:
                    mime = {".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg"}.get(image.suffix.lower())
                    if mime is None:
                        raise ValueError(f"{image}: expected PNG or JPEG diffuse texture")
                    images = gltf.setdefault("images", [])
                    texture_ids[image] = len(images)
                    images.append({"bufferView": view(image.read_bytes()), "mimeType": mime})
                    gltf.setdefault("textures", []).append({"source": texture_ids[image]})
                pbr["baseColorTexture"] = {"index": texture_ids[image]}
            else:
                pbr["baseColorFactor"] = surface.get("baseColorFactor", (1, 1, 1, 1))
            material_ids[name] = len(gltf["materials"])
            gltf["materials"].append({"pbrMetallicRoughness": pbr})
        positions, texcoords, normals = zip(*vertices)
        attributes = {
            "POSITION": accessor(positions, "3f", 5126, "VEC3", 34962,
                                 min=list(map(min, zip(*positions))), max=list(map(max, zip(*positions)))),
            "NORMAL": accessor(normals, "3f", 5126, "VEC3", 34962),
            "TEXCOORD_0": accessor(texcoords, "2f", 5126, "VEC2", 34962),
        }
        gltf["meshes"][0]["primitives"].append({
            "attributes": attributes, "material": material_ids[name],
            "indices": accessor([(index,) for index in indices], "H", 5123, "SCALAR", 34963),
        })

    binary.extend(bytes(-len(binary) % 4))
    gltf["buffers"] = [{"byteLength": len(binary)}]
    document = json.dumps(gltf, separators=(",", ":")).encode()
    document += b" " * (-len(document) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 28 + len(document) + len(binary))
            + struct.pack("<I4s", len(document), b"JSON") + document
            + struct.pack("<I4s", len(binary), b"BIN\0") + binary)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", choices=TARGETS, required=True)
    parser.add_argument("--source", type=Path, required=True, help="asset directory")
    parser.add_argument("--output", type=Path, required=True, help="destination asset directory")
    args = parser.parse_args()
    if not args.source.is_dir() or args.source.resolve() == args.output.resolve():
        parser.error("source must exist and output must be a different directory")
    try:
        sources = sorted(path for path in args.source.rglob("*")
                         if path.suffix.lower() == ".obj" and path.is_file())
        args.output.mkdir(parents=True, exist_ok=True)
        destinations = set()
        for source in sources:
            relative = source.relative_to(args.source).with_suffix(f".{args.target}.glb")
            key = relative.as_posix().casefold()
            if key in destinations or (args.source / relative).exists():
                raise ValueError(f"generated asset name collides with another asset: {relative}")
            destinations.add(key)
            dest = args.output / relative
            data = convert_model(source, args.target)
            if dest.is_file() and dest.read_bytes() == data:
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as output:
                temp = Path(output.name)
                try:
                    output.write(data)
                    output.close()
                    temp.replace(dest)
                finally:
                    temp.unlink(missing_ok=True)
    except (OSError, ValueError, OverflowError, struct.error) as error:
        parser.exit(1, f"Model conversion failed: {error}\n")


if __name__ == "__main__":
    main()
