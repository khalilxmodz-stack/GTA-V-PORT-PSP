#!/usr/bin/env python3
"""Convert a static GLB model into PSP-friendly C arrays with RGB565 textures."""
import argparse
import io
import json
import struct
import zlib
from pathlib import Path

PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"

def read_glb(path):
    data = Path(path).read_bytes()
    if len(data) < 20 or data[:4] != b"glTF":
        raise ValueError("Input is not a valid GLB file")
    version, total_length = struct.unpack_from("<II", data, 4)
    if version != 2 or total_length > len(data):
        raise ValueError("Only GLB 2.0 is supported")
    offset, document, binary = 12, None, b""
    while offset + 8 <= total_length:
        chunk_length, chunk_type = struct.unpack_from("<II", data, offset)
        offset += 8
        chunk = data[offset:offset + chunk_length]
        offset += chunk_length
        if chunk_type == 0x4E4F534A:
            document = json.loads(chunk.decode("utf-8").rstrip(" \t\r\n\0"))
        elif chunk_type == 0x004E4942:
            binary = chunk
    if document is None:
        raise ValueError("GLB has no JSON chunk")
    return document, binary

def decode_png(data):
    if not data.startswith(PNG_SIGNATURE):
        raise ValueError("Embedded texture is not PNG")
    offset, width, height = 8, None, None
    bit_depth = color_type = interlace = None
    compressed, palette, transparency = bytearray(), b"", b""
    while offset + 12 <= len(data):
        length = struct.unpack_from(">I", data, offset)[0]
        kind = data[offset + 4:offset + 8]
        payload = data[offset + 8:offset + 8 + length]
        offset += 12 + length
        if kind == b"IHDR":
            width, height, bit_depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", payload)
        elif kind == b"IDAT":
            compressed.extend(payload)
        elif kind == b"PLTE":
            palette = payload
        elif kind == b"tRNS":
            transparency = payload
        elif kind == b"IEND":
            break
    if not width or not height or interlace != 0:
        raise ValueError("Unsupported PNG dimensions or interlacing")
    if bit_depth not in (8, 4, 2, 1):
        raise ValueError("Unsupported PNG bit depth")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color_type)
    if channels is None or (color_type != 3 and bit_depth != 8):
        raise ValueError("Unsupported PNG color type or bit depth")
    raw = zlib.decompress(bytes(compressed))
    row_bytes = (width * channels * bit_depth + 7) // 8
    bpp = max(1, (channels * bit_depth + 7) // 8)
    rows, previous, cursor = [], bytearray(row_bytes), 0
    for _ in range(height):
        filter_type = raw[cursor]
        cursor += 1
        source = raw[cursor:cursor + row_bytes]
        cursor += row_bytes
        row = bytearray(row_bytes)
        for i in range(row_bytes):
            left = row[i - bpp] if i >= bpp else 0
            up = previous[i]
            upper_left = previous[i - bpp] if i >= bpp else 0
            if filter_type == 0:
                predictor = 0
            elif filter_type == 1:
                predictor = left
            elif filter_type == 2:
                predictor = up
            elif filter_type == 3:
                predictor = (left + up) // 2
            elif filter_type == 4:
                estimate = left + up - upper_left
                pa, pb, pc = abs(estimate - left), abs(estimate - up), abs(estimate - upper_left)
                predictor = left if pa <= pb and pa <= pc else (up if pb <= pc else upper_left)
            else:
                raise ValueError("Unknown PNG row filter")
            row[i] = (source[i] + predictor) & 0xFF
        rows.append(row)
        previous = row
    rgb = bytearray(width * height * 3)
    for y, row in enumerate(rows):
        for x in range(width):
            if color_type == 6:
                r, g, b = row[x * 4:x * 4 + 3]
            elif color_type == 2:
                r, g, b = row[x * 3:x * 3 + 3]
            elif color_type == 0:
                r = g = b = row[x]
            elif color_type == 4:
                r = g = b = row[x * 2]
            else:
                bit = x * bit_depth
                shift = 8 - bit_depth - (bit % 8)
                index = (row[bit // 8] >> shift) & ((1 << bit_depth) - 1)
                pos = index * 3
                if pos + 2 >= len(palette):
                    raise ValueError("Indexed PNG has an invalid palette index")
                r, g, b = palette[pos:pos + 3]
                if transparency and index < len(transparency):
                    alpha = transparency[index]
                    r, g, b = (r * alpha // 255, g * alpha // 255, b * alpha // 255)
            target = (y * width + x) * 3
            rgb[target:target + 3] = bytes((r, g, b))
    return width, height, rgb

def decode_image(data):
    if data.startswith(PNG_SIGNATURE):
        return decode_png(data)
    try:
        from PIL import Image
    except ImportError as error:
        raise ValueError("JPEG textures require Pillow in the build environment") from error
    image = Image.open(io.BytesIO(data)).convert("RGB")
    width, height = image.size
    return width, height, bytearray(image.tobytes())

def resize_rgb(width, height, rgb, maximum):
    scale = min(1.0, float(maximum) / max(width, height))
    out_w = max(1, min(maximum, int(round(width * scale))))
    out_h = max(1, min(maximum, int(round(height * scale))))
    output = bytearray(out_w * out_h * 3)
    for y in range(out_h):
        source_y = min(height - 1, int(y * height / out_h))
        for x in range(out_w):
            source_x = min(width - 1, int(x * width / out_w))
            source = (source_y * width + source_x) * 3
            target = (y * out_w + x) * 3
            output[target:target + 3] = rgb[source:source + 3]
    return out_w, out_h, output

def to_rgb565(rgb):
    return [((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3)
            for i in range(0, len(rgb), 3)]

def identity_matrix():
    return [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]

def multiply_matrix(a, b):
    result = [0.0] * 16
    for column in range(4):
        for row in range(4):
            result[column * 4 + row] = sum(
                a[k * 4 + row] * b[column * 4 + k] for k in range(4))
    return result

def node_matrix(node):
    if "matrix" in node:
        return [float(v) for v in node["matrix"]]
    tx, ty, tz = node.get("translation", (0.0, 0.0, 0.0))
    sx, sy, sz = node.get("scale", (1.0, 1.0, 1.0))
    qx, qy, qz, qw = node.get("rotation", (0.0, 0.0, 0.0, 1.0))
    return [
        (1 - 2*qy*qy - 2*qz*qz) * sx, (2*qx*qy + 2*qw*qz) * sx,
        (2*qx*qz - 2*qw*qy) * sx, 0.0,
        (2*qx*qy - 2*qw*qz) * sy, (1 - 2*qx*qx - 2*qz*qz) * sy,
        (2*qy*qz + 2*qw*qx) * sy, 0.0,
        (2*qx*qz + 2*qw*qy) * sz, (2*qy*qz - 2*qw*qx) * sz,
        (1 - 2*qx*qx - 2*qy*qy) * sz, 0.0,
        tx, ty, tz, 1.0]

def accessor_values(document, binary, accessor_index):
    accessor = document["accessors"][accessor_index]
    view = document["bufferViews"][accessor["bufferView"]]
    formats = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}
    component_format = formats.get(accessor["componentType"])
    if component_format is None:
        raise ValueError("Unsupported glTF accessor component type")
    components = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[accessor["type"]]
    size = struct.calcsize("<" + component_format) * components
    stride = view.get("byteStride", size)
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    return [struct.unpack_from("<" + component_format * components,
                               binary, start + item * stride)
            for item in range(accessor["count"])]

def build_world_matrices(document):
    nodes = document.get("nodes", [])
    world = [None] * len(nodes)
    def visit(index, parent):
        world[index] = multiply_matrix(parent, node_matrix(nodes[index]))
        for child in nodes[index].get("children", []):
            visit(child, world[index])
    scene_index = document.get("scene", 0)
    roots = document.get("scenes", [{}])[scene_index].get("nodes", [])
    for root in roots:
        visit(root, identity_matrix())
    for index in range(len(nodes)):
        if world[index] is None:
            visit(index, identity_matrix())
    return world

def transform_position(matrix, point):
    x, y, z = point
    return (matrix[0] * x + matrix[4] * y + matrix[8] * z + matrix[12],
            matrix[1] * x + matrix[5] * y + matrix[9] * z + matrix[13],
            matrix[2] * x + matrix[6] * y + matrix[10] * z + matrix[14])

def emit_array(lines, c_type, name, values, per_line=12):
    lines.append("static const %s %s[%d] __attribute__((aligned(16))) = {" %
                 (c_type, name, len(values)))
    for start in range(0, len(values), per_line):
        lines.append("    " + ", ".join(str(value) for value in values[start:start + per_line]) + ",")
    lines.extend(["};", ""])

def simplify_primitive_positions(positions, indices, target_ratio):
    """Conservatively cluster nearby vertices and discard collapsed triangles."""
    triangles = [indices[i:i + 3] for i in range(0, len(indices) - 2, 3)]
    if target_ratio >= 0.999 or len(triangles) < 500:
        return positions, triangles, 1.0

    minimum = [min(point[axis] for point in positions) for axis in range(3)]
    maximum = [max(point[axis] for point in positions) for axis in range(3)]
    extent = max(maximum[axis] - minimum[axis] for axis in range(3))
    if extent <= 1.0e-8:
        return positions, triangles, 1.0

    # Try progressively coarser spatial grids and choose the least destructive
    # result that reaches the requested triangle budget.
    candidates = (48, 40, 32, 28, 24, 20, 18, 16, 14, 12, 10, 8, 6, 4)
    best = None
    best_ratio = 1.0

    for divisions in candidates:
        sums, counts, keys = {}, {}, []
        for point in positions:
            key = tuple(
                max(0, min(divisions - 1,
                           int((point[axis] - minimum[axis]) / extent * divisions)))
                for axis in range(3)
            )
            keys.append(key)
            if key not in sums:
                sums[key] = [0.0, 0.0, 0.0]
                counts[key] = 0
            for axis in range(3):
                sums[key][axis] += point[axis]
            counts[key] += 1

        centers = {
            key: tuple(sums[key][axis] / counts[key] for axis in range(3))
            for key in sums
        }
        reduced = []
        for triangle in triangles:
            k0, k1, k2 = keys[triangle[0]], keys[triangle[1]], keys[triangle[2]]
            if k0 == k1 or k1 == k2 or k2 == k0:
                continue
            p0, p1, p2 = centers[k0], centers[k1], centers[k2]
            e1 = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
            e2 = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
            nx = e1[1] * e2[2] - e1[2] * e2[1]
            ny = e1[2] * e2[0] - e1[0] * e2[2]
            nz = e1[0] * e2[1] - e1[1] * e2[0]
            if nx * nx + ny * ny + nz * nz < extent ** 4 * 1.0e-12:
                continue
            reduced.append(triangle)

        ratio = len(reduced) / float(len(triangles))
        if ratio < best_ratio:
            best = (centers, keys, reduced)
            best_ratio = ratio
        if ratio <= target_ratio:
            best = (centers, keys, reduced)
            best_ratio = ratio
            break

    if best is None or best_ratio > 0.97:
        return positions, triangles, 1.0

    centers, keys, reduced = best
    clustered_positions = [centers[key] for key in keys]
    return clustered_positions, reduced, best_ratio


def merge_meshes_by_texture(meshes):
    """Combine mesh primitives sharing a texture to reduce PSP draw calls."""
    grouped = {}
    for vertices, texture_index in meshes:
        grouped.setdefault(texture_index, []).extend(vertices)
    merged = [(vertices, texture_index)
              for texture_index, vertices in sorted(grouped.items()) if vertices]
    print("Merged %d source parts into %d material batches" % (len(meshes), len(merged)))
    return merged

def enforce_triangle_budget(meshes, maximum_triangles):
    """Cap the whole character to a precise triangle budget, preserving every mesh."""
    counts = [len(vertices) // 3 for vertices, _ in meshes]
    total = sum(counts)
    if total <= maximum_triangles:
        print("Global triangle budget: %d / %d (already below cap)" %
              (total, maximum_triangles))
        return meshes

    quotas = [int(count * maximum_triangles / float(total)) for count in counts]
    remaining = maximum_triangles - sum(quotas)

    # Distribute leftover triangles to the meshes with the largest fractional quota.
    fractions = [
        (count * maximum_triangles / float(total) - quotas[index], index)
        for index, count in enumerate(counts)
    ]
    fractions.sort(reverse=True)
    for _, index in fractions[:remaining]:
        quotas[index] += 1

    reduced_meshes = []
    for mesh_index, ((vertices, texture_index), quota) in enumerate(zip(meshes, quotas)):
        triangle_count = counts[mesh_index]
        if quota >= triangle_count:
            reduced_meshes.append((vertices, texture_index))
            continue
        if quota <= 0:
            continue

        # Stratified sampling retains coverage across the primitive's index stream.
        selected = []
        previous = -1
        for sample in range(quota):
            triangle_index = int((sample + 0.5) * triangle_count / float(quota))
            if triangle_index == previous:
                continue
            previous = triangle_index
            start = triangle_index * 3
            selected.extend(vertices[start:start + 3])
        reduced_meshes.append((selected, texture_index))
        print("  budget mesh %d: %d -> %d triangles" %
              (mesh_index, triangle_count, len(selected) // 3))

    final_total = sum(len(vertices) // 3 for vertices, _ in reduced_meshes)
    if final_total != maximum_triangles:
        raise ValueError("Triangle budget mismatch: expected %d, got %d" %
                         (maximum_triangles, final_total))
    print("Global triangle budget: %d / %d" % (final_total, maximum_triangles))
    return reduced_meshes


def emit_mesh_collection(lines, prefix, label, meshes, texture_count):
    if not meshes:
        lines.append("static const GtaMesh %s_%s_meshes[1] = {{0, 0, 0}};" % (prefix, label))
        lines.append("#define %s_%s_MESH_COUNT 0" % (prefix.upper(), label.upper()))
        return
    for mesh_index, (vertices, _) in enumerate(meshes):
        symbol = ("%s_mesh_%d_vertices" % (prefix, mesh_index) if label == "body"
                  else "%s_%s_mesh_%d_vertices" % (prefix, label, mesh_index))
        lines.append("static const GtaVertex %s[%d] __attribute__((aligned(16))) = {" %
                     (symbol, len(vertices)))
        for u, v, nx, ny, nz, x, y, z in vertices:
            lines.append("    {%.6ff, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff}," %
                         (u, v, nx, ny, nz, x, y, z))
        lines.extend(["};", ""])
    array_name = "%s_meshes" % prefix if label == "body" else "%s_%s_meshes" % (prefix, label)
    count_name = "%s_MESH_COUNT" % prefix.upper() if label == "body" else "%s_%s_MESH_COUNT" % (prefix.upper(), label.upper())
    lines.append("static const GtaMesh %s[] = {" % array_name)
    for index, (vertices, image_index) in enumerate(meshes):
        symbol = ("%s_mesh_%d_vertices" % (prefix, index) if label == "body"
                  else "%s_%s_mesh_%d_vertices" % (prefix, label, index))
        texture_ref = ("&%s_textures[%d]" % (prefix, image_index)
                       if 0 <= image_index < texture_count else "0")
        lines.append("    {%s, %d, %s}," % (symbol, len(vertices), texture_ref))
    lines.extend(["};", "#define %s (sizeof(%s) / sizeof(%s[0]))" %
                  (count_name, array_name, array_name), ""])


def convert(input_path, output_path, maximum_texture, target_triangle_ratio,
            target_triangles, prefix, separate_wheels=False,
            wheel_triangle_budget=0):
    document, binary = read_glb(input_path)
    world_matrices = build_world_matrices(document)
    nodes = document.get("nodes", [])
    parents = [-1] * len(nodes)
    for parent_index, node in enumerate(nodes):
        for child_index in node.get("children", []):
            parents[child_index] = parent_index

    wheel_roots = [index for index, node in enumerate(nodes)
                   if node.get("name", "").strip().lower() == "wheel"] if separate_wheels else []
    if separate_wheels and len(wheel_roots) != 4:
        raise ValueError("Expected exactly four named wheel nodes, found %d" % len(wheel_roots))
    wheel_lookup = {node_index: wheel_index
                    for wheel_index, node_index in enumerate(wheel_roots)}
    wheel_pivots = [world_matrices[index][12:15] for index in wheel_roots]

    texture_pixels, texture_sizes = [], []
    for image in document.get("images", []):
        view = document["bufferViews"][image["bufferView"]]
        start = view.get("byteOffset", 0)
        image_data = binary[start:start + view["byteLength"]]
        width, height, rgb = decode_image(image_data)
        width, height, rgb = resize_rgb(width, height, rgb, maximum_texture)
        texture_sizes.append((width, height))
        texture_pixels.append(to_rgb565(rgb))

    declared_mesh_triangles = 0
    accessors = document.get("accessors", [])
    for source_mesh in document.get("meshes", []):
        for source_primitive in source_mesh.get("primitives", []):
            if source_primitive.get("mode", 4) != 4:
                continue
            if "indices" in source_primitive:
                declared_mesh_triangles += accessors[source_primitive["indices"]]["count"] // 3
            else:
                position_accessor = source_primitive["attributes"]["POSITION"]
                declared_mesh_triangles += accessors[position_accessor]["count"] // 3

    texture_lookup = [texture.get("source", -1) for texture in document.get("textures", [])]
    body_parts, wheel_parts = [], [[] for _ in wheel_roots]
    all_positions = []
    source_triangles = 0

    for node_index, node in enumerate(nodes):
        if "mesh" not in node:
            continue
        source_mesh = document["meshes"][node["mesh"]]
        wheel_index = None
        ancestor = node_index
        while ancestor >= 0:
            if ancestor in wheel_lookup:
                wheel_index = wheel_lookup[ancestor]
                break
            ancestor = parents[ancestor]

        for primitive in source_mesh.get("primitives", []):
            if primitive.get("mode", 4) != 4:
                continue
            attributes = primitive["attributes"]
            positions = accessor_values(document, binary, attributes["POSITION"])
            texcoords = (accessor_values(document, binary, attributes["TEXCOORD_0"])
                         if "TEXCOORD_0" in attributes else [(0.0, 0.0)] * len(positions))
            indices = ([value[0] for value in accessor_values(document, binary, primitive["indices"])]
                       if "indices" in primitive else list(range(len(positions))))
            transformed = [transform_position(world_matrices[node_index], point)
                           for point in positions]
            all_positions.extend(transformed)
            source_triangles += len(indices) // 3

            if wheel_index is None:
                geometry_positions = transformed
            else:
                pivot = wheel_pivots[wheel_index]
                geometry_positions = [
                    (point[0] - pivot[0], point[1] - pivot[1], point[2] - pivot[2])
                    for point in transformed
                ]

            material_index = primitive.get("material", -1)
            image_index = -1
            if material_index >= 0:
                material = document.get("materials", [])[material_index]
                texture_ref = material.get("pbrMetallicRoughness", {}).get(
                    "baseColorTexture", {}).get("index", -1)
                if 0 <= texture_ref < len(texture_lookup):
                    image_index = texture_lookup[texture_ref]

            simplified_positions, triangles, kept_ratio = simplify_primitive_positions(
                geometry_positions, indices, target_triangle_ratio)
            vertices = []
            for triangle in triangles:
                i0, i1, i2 = triangle
                p0 = simplified_positions[i0]
                p1 = simplified_positions[i1]
                p2 = simplified_positions[i2]
                e1 = (p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2])
                e2 = (p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2])
                nx = e1[1] * e2[2] - e1[2] * e2[1]
                ny = e1[2] * e2[0] - e1[0] * e2[2]
                nz = e1[0] * e2[1] - e1[1] * e2[0]
                normal_length = (nx * nx + ny * ny + nz * nz) ** 0.5
                if normal_length > 1.0e-8:
                    nx, ny, nz = nx / normal_length, ny / normal_length, nz / normal_length
                else:
                    nx, ny, nz = 0.0, 1.0, 0.0
                for vertex_index in triangle:
                    x, y, z = simplified_positions[vertex_index]
                    u, v = texcoords[vertex_index]
                    vertices.append((float(u), float(v), nx, ny, nz, x, y, z))
            if vertices:
                original_count = max(1, len(indices) // 3)
                if wheel_index is None:
                    body_parts.append((vertices, image_index))
                else:
                    wheel_parts[wheel_index].append((vertices, image_index))

    if not body_parts and not any(wheel_parts):
        raise ValueError("No triangle meshes were found in the GLB")

    body_meshes = merge_meshes_by_texture(body_parts)
    merged_wheels = [merge_meshes_by_texture(parts) for parts in wheel_parts]

    # Keep a dedicated combined triangle cap for the four animated wheel groups.
    # The vehicle body is excluded so wheel optimization does not consume body detail.
    if separate_wheels and wheel_triangle_budget > 0:
        wheel_sizes = [len(collection) for collection in merged_wheels]
        flat_wheels = [mesh for collection in merged_wheels for mesh in collection]
        wheel_before = sum(len(vertices) // 3 for vertices, _ in flat_wheels)
        reduced_wheels = enforce_triangle_budget(flat_wheels, wheel_triangle_budget)
        cursor = 0
        rebuilt_wheels = []
        for collection_size in wheel_sizes:
            rebuilt_wheels.append(reduced_wheels[cursor:cursor + collection_size])
            cursor += collection_size
        if cursor != len(reduced_wheels):
            raise ValueError("Unable to split the wheel triangle budget across four wheels")
        merged_wheels = rebuilt_wheels
        wheel_after = sum(len(vertices) // 3
                          for collection in merged_wheels
                          for vertices, _ in collection)
        if wheel_after > wheel_triangle_budget:
            raise ValueError("Wheel triangle budget exceeded: %d > %d" %
                             (wheel_after, wheel_triangle_budget))
        print("Wheel-only triangle budget: %d -> %d / %d" %
              (wheel_before, wheel_after, wheel_triangle_budget))

    collections = [body_meshes] + merged_wheels if separate_wheels else [body_meshes]
    triangle_total = sum(len(vertices) // 3
                         for collection in collections
                         for vertices, _ in collection)
    print("GLB total mesh-data triangles: %d" % declared_mesh_triangles)
    print("Instantiated scene triangle count: %d" % source_triangles)
    print("Before global budget: %d triangles" % triangle_total)

    if triangle_total > target_triangles:
        sizes = [len(collection) for collection in collections]
        flat_meshes = [mesh for collection in collections for mesh in collection]
        reduced = enforce_triangle_budget(flat_meshes, target_triangles)
        cursor = 0
        collections = []
        for collection_size in sizes:
            collections.append(reduced[cursor:cursor + collection_size])
            cursor += collection_size
        if cursor != len(reduced):
            raise ValueError("Unable to split the triangle budget across wheel groups")
        body_meshes = collections[0]
        merged_wheels = collections[1:]
    else:
        print("Global triangle budget: %d / %d (global cap not reached)" %
              (triangle_total, target_triangles))

    min_x = min(point[0] for point in all_positions)
    max_x = max(point[0] for point in all_positions)
    min_y = min(point[1] for point in all_positions)
    max_y = max(point[1] for point in all_positions)
    min_z = min(point[2] for point in all_positions)
    max_z = max(point[2] for point in all_positions)
    center_x = (min_x + max_x) * 0.5
    center_z = (min_z + max_z) * 0.5

    guard = prefix.upper() + "_GENERATED_MODEL_H"
    lines = [
        "/* Generated by tools/convert_glb.py. Do not edit by hand. */",
        "#ifndef " + guard,
        "#define " + guard,
        "#include <stddef.h>",
        "#ifndef GTA5PORT_MODEL_TYPES_DEFINED",
        "#define GTA5PORT_MODEL_TYPES_DEFINED",
        "typedef struct { float u, v, nx, ny, nz, x, y, z; } GtaVertex;",
        "typedef struct { unsigned short width, height; const unsigned short *pixels; } GtaTexture;",
        "typedef struct { const GtaVertex *vertices; unsigned int vertex_count; const GtaTexture *texture; } GtaMesh;",
        "#endif",
        ""
    ]
    for index, pixels in enumerate(texture_pixels):
        emit_array(lines, "unsigned short", "%s_texture_%d_pixels" % (prefix, index), pixels)
    if texture_sizes:
        lines.append("static const GtaTexture %s_textures[] = {" % prefix)
        for index, (width, height) in enumerate(texture_sizes):
            lines.append("    {%d, %d, %s_texture_%d_pixels}," % (width, height, prefix, index))
        lines.extend(["};", ""])
    else:
        lines.extend(["static const GtaTexture %s_textures[1] = {{0, 0, 0}};" % prefix, ""])

    normalized_body = []
    for vertices, texture_index in body_meshes:
        normalized = [(u, v, nx, ny, nz, x - center_x, y - min_y, z - center_z)
                      for u, v, nx, ny, nz, x, y, z in vertices]
        normalized_body.append((normalized, texture_index))
    emit_mesh_collection(lines, prefix, "body", normalized_body, len(texture_sizes))

    if separate_wheels:
        for wheel_index, collection in enumerate(merged_wheels):
            emit_mesh_collection(lines, prefix, "wheel_%d" % wheel_index,
                                 collection, len(texture_sizes))
        lines.append("static const float %s_wheel_pivots[4][3] = {" % prefix)
        for pivot in wheel_pivots:
            lines.append("    {%.6ff, %.6ff, %.6ff}," %
                         (pivot[0] - center_x, pivot[1] - min_y, pivot[2] - center_z))
        lines.extend(["};", ""])

    count_macro = prefix.upper() + "_SOURCE_TRIANGLES"
    actual_triangles = sum(len(vertices) // 3
                           for collection in ([body_meshes] + merged_wheels
                                              if separate_wheels else [body_meshes])
                           for vertices, _ in collection)
    lines.append("#define %s %d" % (count_macro, actual_triangles))
    lines.append("#endif")

    Path(output_path).parent.mkdir(parents=True, exist_ok=True)
    Path(output_path).write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("Converted body: %d batches; wheels: %s; %d triangles, %d textures -> %s" %
          (len(body_meshes),
           ",".join(str(len(collection)) for collection in merged_wheels) if separate_wheels else "not separated",
           actual_triangles, len(texture_pixels), output_path))
    print("Model bounds: %.3f x %.3f x %.3f units" %
          (max_x - min_x, max_y - min_y, max_z - min_z))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", required=True)
    parser.add_argument("--output", required=True)
    parser.add_argument("--max-texture", type=int, default=128)
    parser.add_argument("--triangle-ratio", type=float, default=0.2765,
                        help="Target fraction of source triangles to keep (0.0-1.0)")
    parser.add_argument("--target-triangles", type=int, default=8000,
                        help="Maximum total triangles in the generated model")
    parser.add_argument("--separate-wheels", action="store_true",
                        help="Separate four nodes named wheel into independent meshes")
    parser.add_argument("--wheel-triangle-budget", type=int, default=0,
                        help="Maximum combined triangles across the four wheel groups")
    parser.add_argument("--prefix", default="gta",
                        help="C symbol prefix for this generated model")
    args = parser.parse_args()
    if not args.prefix.replace("_", "").isalnum() or args.prefix[0].isdigit():
        raise SystemExit("--prefix must be a C identifier prefix")
    if args.max_texture < 16:
        raise SystemExit("--max-texture must be at least 16")
    if not 0.05 <= args.triangle_ratio <= 1.0:
        raise SystemExit("--triangle-ratio must be between 0.05 and 1.0")
    if args.target_triangles < 500:
        raise SystemExit("--target-triangles must be at least 500")
    if args.wheel_triangle_budget < 0:
        raise SystemExit("--wheel-triangle-budget cannot be negative")
    if args.wheel_triangle_budget and not args.separate_wheels:
        raise SystemExit("--wheel-triangle-budget requires --separate-wheels")
    convert(args.input, args.output, args.max_texture,
            args.triangle_ratio, args.target_triangles, args.prefix,
            args.separate_wheels, args.wheel_triangle_budget)

if __name__ == "__main__":
    main()
