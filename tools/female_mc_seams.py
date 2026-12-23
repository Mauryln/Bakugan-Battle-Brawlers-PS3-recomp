"""Unify the head and body neck boundary rings of the female MC base."""
from types import SimpleNamespace
import numpy as np

from build_female_mc_assets import binding_for
from female_mc_tailor import put_xyz, smoothstep, recompute_normals


def _skin_draw_index(group, materials, bindings):
    mesh, vertices, palette, draws = group
    matches = [index for index, (material, _) in enumerate(draws)
               if binding_for(materials[material], bindings).endswith("_skin")]
    if len(matches) != 1:
        raise ValueError(f"Expected one skin draw, found {len(matches)}")
    return matches[0]


def _face_components(pos, faces):
    unique, weld = np.unique(np.round(pos, 3), axis=0, return_inverse=True)
    mapped = weld[faces]
    parent = list(range(len(unique)))

    def find(value):
        while parent[value] != value:
            parent[value] = parent[parent[value]]
            value = parent[value]
        return value

    for a, b, c in mapped:
        root = find(int(a))
        parent[find(int(b))] = root
        parent[find(int(c))] = root
    components = np.array([find(index) for index in range(len(unique))])
    return components, weld


def clean_head_fragments(head_groups, materials, bindings, minimum_y=120.0):
    """Remove the disconnected donor shoulder flakes from head and outline."""
    updated = []
    removed = 0
    for group in head_groups:
        mesh, vertices, palette, draws = group
        if mesh.kind == 0x187:
            pos = vertices[:, :12].copy().view(">f4").astype(float)
            skin_draw = _skin_draw_index(group, materials, bindings)
            new_draws = []
            for index, (material, faces) in enumerate(draws):
                if index != skin_draw or not len(faces):
                    new_draws.append((material, faces))
                    continue
                components, weld = _face_components(pos, faces)
                max_y = {}
                for node in range(int(components.max()) + 1):
                    rows = np.where(components == node)[0]
                    if len(rows):
                        max_y[node] = float(pos[rows, 1].max())
                mapped = weld[faces]
                component_ids = components[mapped[:, 0]]
                keep = np.array([max_y[int(cid)] >= minimum_y for cid in component_ids],
                                dtype=bool)
                centers = pos[faces].mean(axis=1)
                keep &= ~((centers[:, 1] < 118.8) & (np.abs(centers[:, 0]) > 7.0))
                removed += int(np.count_nonzero(~keep))
                if keep.any():
                    new_draws.append((material, faces[keep]))
            updated.append((mesh, vertices, palette, new_draws))
        elif mesh.kind == 0x181:
            pos = vertices[:, :12].copy().view(">f4").astype(float)
            new_draws = []
            for material, faces in draws:
                centers = pos[faces].mean(axis=1)
                keep = ~((centers[:, 1] < 118.8) & (np.abs(centers[:, 0]) > 7.0))
                if keep.any():
                    new_draws.append((material, faces[keep]))
            updated.append((mesh, vertices, palette, new_draws))
        else:
            updated.append(group)
    return updated, removed


def _ordered_boundaries(pos, faces):
    unique, weld = np.unique(np.round(pos, 3), axis=0, return_inverse=True)
    representative = {}
    for index, value in enumerate(weld):
        representative.setdefault(int(value), index)
    mapped = weld[faces]
    valid = ((mapped[:, 0] != mapped[:, 1]) & (mapped[:, 1] != mapped[:, 2])
             & (mapped[:, 0] != mapped[:, 2]))
    mapped = mapped[valid]
    edges = np.sort(np.concatenate((mapped[:, [0, 1]], mapped[:, [1, 2]],
                                    mapped[:, [2, 0]])), axis=1)
    unique_edges, counts = np.unique(edges, axis=0, return_counts=True)
    boundary = unique_edges[counts == 1]
    adjacency = {}
    for first, second in boundary:
        first, second = int(first), int(second)
        adjacency.setdefault(first, set()).add(second)
        adjacency.setdefault(second, set()).add(first)
    seen, loops = set(), []
    for start in sorted(adjacency):
        if start in seen:
            continue
        if any(len(adjacency[node]) != 2 for node in [start]):
            pass
        component, stack = [start], [start]
        visited = {start}
        while stack:
            node = stack.pop()
            for other in adjacency[node]:
                if other not in visited:
                    visited.add(other)
                    component.append(other)
                    stack.append(other)
        seen.update(component)
        if len(component) < 3 or any(len(adjacency[node]) != 2 for node in component):
            continue
        loop = [min(component)]
        previous = None
        while len(loop) < len(component):
            node = loop[-1]
            options = sorted(adjacency[node])
            nxt = options[0] if options[0] != previous else options[1]
            if nxt in loop and nxt != loop[0]:
                break
            loop.append(nxt)
            previous = node
        if len(loop) == len(component):
            loops.append(loop)
    return loops, representative, weld, unique


def _neck_loop(pos, faces):
    loops, representative, weld, unique = _ordered_boundaries(pos, faces)
    candidates = []
    for loop in loops:
        points = pos[[representative[node] for node in loop]]
        if (112.0 < points[:, 1].min() < 123.2 and points[:, 1].max() < 125.5
                and np.abs(points[:, 0]).max() < 10.0
                and points[:, 2].min() > -6.0 and points[:, 2].max() < 10.0):
            perimeter = float(np.sum(np.linalg.norm(
                np.roll(points, -1, axis=0) - points, axis=1)))
            candidates.append((perimeter, loop, points))
    if not candidates:
        raise ValueError("No neck boundary loop found")
    candidates.sort(key=lambda item: item[0], reverse=True)
    _, loop, points = candidates[0]
    return loop, points, representative, weld, unique


def _subdivide_loop(group, materials, bindings, loop_nodes, pos, representative, weld, target=24):
    mesh, vertices, palette, draws = group
    skin_draw = _skin_draw_index(group, materials, bindings)
    faces = draws[skin_draw][1].copy()
    missing = target - len(loop_nodes)
    if missing < 0 or missing > len(loop_nodes):
        raise ValueError(f"Cannot resample loop of {len(loop_nodes)} to {target}")
    lengths = []
    for index in range(len(loop_nodes)):
        pa = pos[representative[loop_nodes[index]]]
        pb = pos[representative[loop_nodes[(index + 1) % len(loop_nodes)]]]
        lengths.append((float(np.linalg.norm(pa - pb)), index))
    split_edges = {index for _, index in sorted(lengths, reverse=True)[:missing]}
    # Original actual boundary edges and their unique adjacent triangle.
    edge_entries = {}
    for face_index, triangle in enumerate(faces):
        for corner in range(3):
            a, b = int(triangle[corner]), int(triangle[(corner + 1) % 3])
            edge_entries.setdefault(tuple(sorted((a, b))), []).append(
                (face_index, corner, a, b))
    actual_boundary = []
    for key, entries in edge_entries.items():
        if len(entries) == 1:
            a, b = key
            actual_boundary.append((int(weld[a]), int(weld[b]), a, b))
    new_rows = []
    new_welds = []
    new_loop_nodes = []
    next_vertex = len(vertices)
    next_node = int(np.max(weld)) + 1
    for edge_index in range(len(loop_nodes)):
        node_a = int(loop_nodes[edge_index])
        node_b = int(loop_nodes[(edge_index + 1) % len(loop_nodes)])
        new_loop_nodes.append(node_a)
        if edge_index not in split_edges:
            continue
        synthetic_node = next_node
        next_node += 1
        inserted = False
        for weld_a, weld_b, a, b in actual_boundary:
            if {weld_a, weld_b} != {node_a, node_b}:
                continue
            face_index = None
            positions = None
            for index, triangle in enumerate(faces):
                values = [int(triangle[0]), int(triangle[1]), int(triangle[2])]
                if a in values and b in values:
                    face_index = index
                    positions = values
                    break
            if face_index is None:
                continue
            first = second = third = None
            for corner in range(3):
                p0, p1 = positions[corner], positions[(corner + 1) % 3]
                if {p0, p1} == {a, b}:
                    first, second, third = p0, p1, positions[(corner + 2) % 3]
                    break
            if first is None:
                continue
            va, vb = vertices[first], vertices[second]
            row = va.copy()
            xa = va[:12].copy().view(">f4").astype(float)
            xb = vb[:12].copy().view(">f4").astype(float)
            midpoint = (xa + xb)*0.5
            put_xyz(row[None, :], midpoint[None, :])
            row[12:16] = np.asarray([1.0], dtype=">f4").view(np.uint8)
            na = va[16:22].copy().view(">i2").astype(float)
            nb = vb[16:22].copy().view(">i2").astype(float)
            row[16:22] = np.ascontiguousarray(
                np.rint((na + nb)*0.5), dtype=">i2").view(np.uint8)
            row[22:24] = row[20:22]
            ua = va[24:32].copy().view(">f4").astype(float)
            ub = vb[24:32].copy().view(">f4").astype(float)
            row[24:32] = np.asarray((ua + ub)*0.5, dtype=">f4").view(np.uint8)
            wa = va[32:48].copy().view(">f4").astype(float)
            wb = vb[32:48].copy().view(">f4").astype(float)
            bones = {}
            for lane in range(4):
                if wa[lane] > 0:
                    bone = int(va[48 + lane])
                    bones[bone] = bones.get(bone, 0.) + 0.5*wa[lane]
                if wb[lane] > 0:
                    bone = int(vb[48 + lane])
                    bones[bone] = bones.get(bone, 0.) + 0.5*wb[lane]
            top = sorted(bones.items(), key=lambda item: item[1], reverse=True)[:4]
            total = sum(weight for _, weight in top) or 1.
            weights = np.zeros(4)
            row[48:52] = 0
            for lane, (bone, weight) in enumerate(top):
                weights[lane] = weight/total
                row[48 + lane] = bone
            row[32:48] = np.asarray(weights, dtype=">f4").view(np.uint8)
            new_rows.append(row)
            new_welds.append(synthetic_node)
            faces[face_index] = [first, next_vertex, third]
            faces = np.concatenate([faces, np.array([[next_vertex, second, third]],
                                                    dtype=int)])
            next_vertex += 1
            inserted = True
        if not inserted:
            raise ValueError("Could not split boundary loop edge")
        new_loop_nodes.append(synthetic_node)
    if len(new_loop_nodes) != target:
        raise ValueError(f"Expected {target} seam nodes, got {len(new_loop_nodes)}")
    if new_rows:
        vertices = np.concatenate([vertices, np.asarray(new_rows, dtype=np.uint8)], axis=0)
    weld_all = np.concatenate([weld, np.asarray(new_welds, dtype=int)])
    pos_all = vertices[:, :12].copy().view(">f4").astype(float)
    updated_draws = list(draws)
    updated_draws[skin_draw] = (draws[skin_draw][0], faces)
    mesh = SimpleNamespace(kind=mesh.kind, positions=pos_all[:, :3], vertices=vertices,
                           accent=getattr(mesh, "accent", None))
    return (mesh, vertices, palette, updated_draws), new_loop_nodes, weld_all, pos_all


def _loop_points(loop_nodes, weld_all, pos_all):
    points = []
    for node in loop_nodes:
        indices = np.where(weld_all == node)[0]
        if not len(indices):
            raise ValueError("Seam vertex has no welded position")
        points.append(pos_all[int(indices[0])])
    return np.asarray(points)


def _align_transform(first, second):
    count = len(first)
    best = None
    for reverse in (False, True):
        candidate = second[::-1] if reverse else second
        for shift in range(count):
            rolled = np.roll(candidate, -shift, axis=0)
            error = float(np.sum((first[:, [0, 2]] - rolled[:, [0, 2]])**2))
            if best is None or error < best[0]:
                best = (error, reverse, shift)
    return best[1], best[2]


def _body_to_canonical(reverse, shift, count):
    mapping = np.zeros(count, dtype=int)
    for canonical in range(count):
        if not reverse:
            body_index = (canonical + shift) % count
        else:
            body_index = (count - 1 - (canonical + shift)) % count
        mapping[body_index] = canonical
    return mapping


def _warp(group, old_points, new_points, radius, forced=None):
    mesh, vertices, palette, draws = group
    pos = vertices[:, :12].copy().view(">f4").astype(float).copy()
    original = pos.copy()
    displacement = new_points - old_points
    for index in range(len(pos)):
        if forced is not None and index in forced:
            pos[index] = forced[index]
            continue
        distances = np.linalg.norm(old_points - original[index], axis=1)
        nearest = int(np.argmin(distances))
        weight = float(1.0 - smoothstep(0.0, radius, float(distances[nearest])))
        if weight > 0:
            pos[index] += displacement[nearest]*weight
    put_xyz(vertices, pos)
    mesh.positions = pos[:, :3]
    mesh.vertices = vertices
    return (mesh, vertices, palette, draws)


def _canonical_normals(points):
    center = points[:, [0, 2]].mean(axis=0)
    normals = np.zeros_like(points)
    normals[:, [0, 2]] = points[:, [0, 2]] - center
    lengths = np.linalg.norm(normals, axis=1)
    lengths[lengths < 1e-8] = 1.0
    normals /= lengths[:, None]
    return normals


def _assign_boundary(group, weld_all, loop_nodes, vertex_count, source, palette,
                     target_positions, normals):
    mesh, vertices, _, draws = group
    neck_bone = int(source.by_name["Bip01_Neck"])
    head_bone = int(source.by_name["Bip01_Head"])
    palette_list = [int(value) for value in palette]
    if neck_bone not in palette_list:
        palette_list.append(neck_bone)
    if head_bone not in palette_list:
        palette_list.append(head_bone)
    new_palette = np.asarray(palette_list, dtype=np.asarray(palette).dtype)
    neck_local = palette_list.index(neck_bone)
    head_local = palette_list.index(head_bone)
    if neck_local > 255 or head_local > 255:
        raise ValueError("Seam palette overflow")
    vertices = vertices.copy()
    node_to_index = {int(node): index for index, node in enumerate(loop_nodes)}
    # Continue the throat profile and skinning through adjacent rows.
    # A single forced ring otherwise leaves the old shoulder flare above it.
    xyz = vertices[:, :12].copy().view(">f4").astype(float)
    cy = target_positions[0, 1]
    dx, dy, dz = xyz[:, 0]-.06, xyz[:, 1]-cy, xyz[:, 2]-.68
    radius = np.hypot(dx, dz)
    blend = (smoothstep(-3., -.7, dy)*(1-smoothstep(2., 4., dy))
             * (1-smoothstep(4.35, 5.7, radius)))
    angle = np.arctan2(dx, dz)
    taper = .08*np.minimum(dy, 3.) - .14*np.minimum(dy, 0.)**2
    xyz[:, 0] += blend*((2.88-taper)*np.sin(angle)-dx)
    xyz[:, 2] += blend*((2.91-taper)*np.cos(angle)-dz)
    put_xyz(vertices, xyz)
    selected = np.where(blend > 0)[0]
    for i in selected:
        w = vertices[i, 32:48].copy().view(">f4").astype(float)
        influences = {}
        for j, value in zip(vertices[i, 48:52], w):
            influences[int(j)] = influences.get(int(j), 0.) + value*(1-blend[i])
        for j in (neck_local, head_local):
            influences[j] = influences.get(j, 0.) + .5*blend[i]
        pairs = sorted(influences.items(), key=lambda pair: -pair[1])[:4]
        values = np.array([value for _, value in pairs])
        vertices[i, 48:52] = 0
        vertices[i, 48:48+len(pairs)] = [j for j, _ in pairs]
        vertices[i, 32:48] = 0
        vertices[i, 32:32+4*len(pairs)] = np.asarray(values/values.sum(), dtype=">f4").view(np.uint8)
        normal = np.array([np.sin(angle[i]), .08, np.cos(angle[i])])
        normal /= np.linalg.norm(normal)
        old = vertices[i, 16:22].copy().view(">i2").astype(float)/32767
        normal = old*(1-blend[i])+normal*blend[i]
        normal /= max(np.linalg.norm(normal), 1e-8)
        vertices[i, 16:24] = np.asarray(np.rint(normal[[0, 1, 2, 2]]*32767), dtype=">i2").view(np.uint8)
    boundary_vertices = []
    for vertex in range(vertex_count):
        node = int(weld_all[vertex])
        if node not in node_to_index:
            continue
        canonical = node_to_index[node]
        boundary_vertices.append((vertex, canonical))
        put_xyz(vertices[vertex:vertex + 1], target_positions[canonical:canonical + 1])
        vertices[vertex, 32:48] = np.asarray([0.5, 0.5, 0.0, 0.0], dtype=">f4").view(np.uint8)
        vertices[vertex, 48:52] = np.asarray([neck_local, head_local, 0, 0], dtype=np.uint8)
        normal = normals[canonical]
        vertices[vertex, 16:24] = np.ascontiguousarray(
            np.rint(normal[[0, 1, 2, 2]]*32767), dtype=">i2").view(np.uint8)
    pos = vertices[:, :12].copy().view(">f4").astype(float)
    mesh = SimpleNamespace(kind=mesh.kind, positions=pos[:, :3], vertices=vertices,
                           accent=getattr(mesh, "accent", None))
    return (mesh, vertices, new_palette, draws), boundary_vertices


def _refresh_outline(outline, surface, skin, width=.095):
    # The weld adds vertices and changes the skinning palette. Rebuild both
    # sides of the outline from the final triangles, including split edges.
    _, v, palette, draws = surface
    pos = v[:, :12].copy().view(">f4").astype(float)
    n = v[:, 16:22].copy().view(">i2").astype(float)/32767
    xyz = pos + width*n
    shell = np.concatenate([v[:, :16], v[:, -20:]], axis=1)
    put_xyz(shell, xyz)
    material = outline[3][0][0]
    return (SimpleNamespace(kind=0x181, positions=xyz, vertices=shell),
            shell, palette, [(material, draws[skin][1][:, ::-1])])


def unify_neck_seam(body_groups, head_groups, source, materials, bindings, target=24):
    """Clean head fragments and weld both neck opening loops to one 24-point ring."""
    head_clean, removed = clean_head_fragments(head_groups, materials, bindings)
    head_surface_index = next(i for i, (m, _, _, _) in enumerate(head_clean) if m.kind == 0x187)
    head_group = head_clean[head_surface_index]
    body_group = body_groups[0]

    h_skin_draw = _skin_draw_index(head_group, materials, bindings)
    h_pos = head_group[1][:, :12].copy().view(">f4").astype(float)
    h_faces = head_group[3][h_skin_draw][1]
    h_loop, h_loop_points, h_rep, h_weld, h_unique = _neck_loop(h_pos, h_faces)

    b_skin_draw = _skin_draw_index(body_group, materials, bindings)
    b_pos = body_group[1][:, :12].copy().view(">f4").astype(float)
    b_faces = body_group[3][b_skin_draw][1]
    b_loop, b_loop_points, b_rep, b_weld, b_unique = _neck_loop(b_pos, b_faces)

    head_new, h_nodes, h_weld_all, h_pos_all = _subdivide_loop(
        head_group, materials, bindings, h_loop, h_pos, h_rep, h_weld, target)
    body_new, b_nodes, b_weld_all, b_pos_all = _subdivide_loop(
        body_group, materials, bindings, b_loop, b_pos, b_rep, b_weld, target)

    h_points = _loop_points(h_nodes, h_weld_all, h_pos_all)
    b_points = _loop_points(b_nodes, b_weld_all, b_pos_all)
    reverse_body, shift_body = _align_transform(h_points, b_points)
    body_mapping = _body_to_canonical(reverse_body, shift_body, target)
    b_aligned = np.empty_like(b_points)
    b_aligned[body_mapping] = b_points
    seam_y = 0.5*(float(h_points[:, 1].mean()) + float(b_points[:, 1].mean()))
    canonical = 0.5*(h_points + b_aligned)
    canonical[:, 1] = seam_y
    for _ in range(2):
        canonical[:, [0, 2]] = (0.2*np.roll(canonical[:, [0, 2]], 1, axis=0)
                                + 0.6*canonical[:, [0, 2]]
                                + 0.2*np.roll(canonical[:, [0, 2]], -1, axis=0))
    # Fit an ellipse tangent to the donor throat. Averaging the shoulder
    # opening with the throat produced a wide pointed ledge at the join.
    angle = np.arctan2(canonical[:, 0]/4.4, (canonical[:, 2]-.7)/3.1)
    canonical[:, 0] = .06 + 2.88*np.sin(angle)
    canonical[:, 2] = .68 + 2.91*np.cos(angle)
    normals = _canonical_normals(canonical)

    # Build forced boundary maps for exact vertex placement.
    def forced_map(nodes, weld_all, vertex_count, targets_for_node):
        mapping = {}
        for index, node in enumerate(nodes):
            for vertex in np.where(weld_all == node)[0]:
                if int(vertex) < vertex_count:
                    mapping[int(vertex)] = targets_for_node[index]
        return mapping

    h_vertex_count_old = len(head_new[1])
    # _subdivide_loop appended midpoint vertices but weld_all length matches all vertices.
    h_forced = forced_map(h_nodes, h_weld_all, len(head_new[1]), canonical)
    b_targets = np.zeros_like(canonical)
    for body_index in range(target):
        b_targets[body_index] = canonical[body_mapping[body_index]]
    b_forced = forced_map(b_nodes, b_weld_all, len(body_new[1]), b_targets)
    head_warped = _warp(head_new, h_points, canonical, 4.5, h_forced)
    body_warped = _warp(body_new, b_points, b_targets, 5.0, b_forced)

    head_outline_index = next((i for i, (m, _, _, _) in enumerate(head_clean)
                               if m.kind == 0x181), None)

    head_surface, h_boundary = _assign_boundary(
        head_warped, h_weld_all, h_nodes, len(head_warped[1]), source,
        head_warped[2], canonical, normals)
    body_surface, b_boundary = _assign_boundary(
        body_warped, b_weld_all, b_nodes, len(body_warped[1]), source,
        body_warped[2], b_targets, normals[body_mapping])
    # Recompute outline shell for the body (same vertex order as surface).
    body_groups = list(body_groups)
    body_groups[0] = body_surface
    body_groups[1] = _refresh_outline(body_groups[1], body_surface, b_skin_draw)
    if head_outline_index is not None:
        head_clean[head_outline_index] = _refresh_outline(
            head_clean[head_outline_index], head_surface, h_skin_draw)
    head_clean[head_surface_index] = head_surface
    # Compare mapped boundary positions/weights/normals for the manifest.
    h_pos = head_surface[1][:, :12].copy().view(">f4").astype(float)
    b_pos_final = body_surface[1][:, :12].copy().view(">f4").astype(float)
    h_w = head_surface[1][:, 32:48].copy().view(">f4")
    b_w = body_surface[1][:, 32:48].copy().view(">f4")
    h_n = head_surface[1][:, 16:22].copy().view(">i2")
    b_n = body_surface[1][:, 16:22].copy().view(">i2")
    h_idx = {canonical: v for v, canonical in h_boundary}
    b_idx = {int(body_mapping[body_index]): v for v, body_index in b_boundary}
    max_pos = max_w = max_n = 0.0
    for body_canonical, h_vertex in h_idx.items():
        b_vertex = b_idx.get(body_canonical)
        if b_vertex is None:
            continue
        max_pos = max(max_pos, float(np.max(np.abs(h_pos[h_vertex] - b_pos_final[b_vertex]))))
        max_w = max(max_w, float(np.max(np.abs(h_w[h_vertex] - b_w[b_vertex]))))
        max_n = max(max_n, float(np.max(np.abs(h_n[h_vertex] - b_n[b_vertex])))/32767.)
    info = {
        "ring_vertices": target,
        "seam_y": round(seam_y, 4),
        "removed_head_fragments": removed,
        "max_boundary_position_error": round(max_pos, 8),
        "max_boundary_weight_error": round(max_w, 8),
        "max_boundary_normal_error": round(max_n, 8),
        "boundary_bones": ["Bip01_Neck", "Bip01_Head"],
        "boundary_weights": [0.5, 0.5],
    }
    return body_groups, head_clean, info
