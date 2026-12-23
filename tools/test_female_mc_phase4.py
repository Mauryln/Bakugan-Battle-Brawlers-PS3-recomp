"""Offline checks for Phase 4 color, eyes/mouth, hair-cap and accessory work."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np

from audit_female_mc import resources
from build_female_mc_assets import DONORS, Mesh, Rig, binding_for, records
from build_female_mc_slots import cap_boxes, members
from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry
from female_mc_colors import convert_gtf_format, gtf_info, par_textures, rgba, varying_swatches

ROOT = Path(__file__).resolve().parent.parent


def lip_mask_stats(texture):
    pixels = rgba(texture)[:, :, :3].reshape(-1, 3).astype(float)
    quantized = (((pixels[:, 0] // 8).astype(int) << 10)
                 | ((pixels[:, 1] // 8).astype(int) << 5)
                 | (pixels[:, 2] // 8).astype(int))
    key = int(np.bincount(quantized, minlength=32768).argmax())
    background = np.median(pixels[quantized == key], axis=0)
    red_green = pixels[:, 0] - pixels[:, 1]
    lum = pixels @ np.array([.299, .587, .114])
    bg_lum = float(background @ np.array([.299, .587, .114]))
    mask = ((red_green > background[0] - background[1] + 18)
            & (lum > 20) & (lum < bg_lum - 20))
    return pixels[mask], background


def check_seam_ring(pmd, rig, seam):
    section = records(pmd)
    skin_bones = {rig.by_name["Bip01_Neck"], rig.by_name["Bip01_Head"]}
    groups = {}
    seam_y = float(seam["seam_y"])
    for record in section[b"PME\x01"]:
        mesh = Mesh(record, rig)
        if mesh.kind != 0x187:
            continue
        palette = [int(value) for value in mesh.palette]
        used = set()
        for material, faces in mesh.draws:
            if "skin" in binding_for(section[b"PMA\x01"][material], section[b"PTE\x01"]):
                used.update(int(value) for value in np.unique(faces))
        for vertex in sorted(used):
            position = mesh.positions[vertex]
            if abs(position[1] - seam_y) > 0.01:
                continue
            weights = mesh.weights[vertex]
            bones = [palette[int(mesh.indices[vertex, lane])]
                     for lane in range(4) if weights[lane] > 1e-6]
            if set(bones) != skin_bones or len(bones) != 2:
                continue
            if not (abs(float(weights.sum()) - 1.0) < 1e-5
                    and abs(float(weights[np.argmax(weights)]) - 0.5) < 1e-4
                    and abs(float(np.sort(weights)[-2]) - 0.5) < 1e-4):
                continue
            key = (round(float(position[0]), 3), round(float(position[2]), 3))
            normal = mesh.vertices[vertex, 16:22].copy().view(">i2").astype(float)/32767
            groups.setdefault(key, []).append((position.copy(), normal, weights.copy()))
    if len(groups) != seam["ring_vertices"]:
        raise ValueError(f"Expected {seam['ring_vertices']} seam positions, got {len(groups)}")
    for key, entries in groups.items():
        if len(entries) < 2:
            raise ValueError(f"Unpaired seam vertex at {key}")
        first_pos, first_normal, first_weight = entries[0]
        for position, normal, weights in entries[1:]:
            if np.max(np.abs(position - first_pos)) > 1e-5:
                raise ValueError("Seam position mismatch")
            if np.max(np.abs(normal - first_normal)) > 1e-3:
                raise ValueError("Seam normal mismatch")
            if np.max(np.abs(weights - first_weight)) > 1e-5:
                raise ValueError("Seam weight mismatch")
    return len(groups)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=ROOT / "game/PS3_GAME/USRDIR")
    parser.add_argument("--work", type=Path, default=ROOT / "mods/female-mc/work")
    args = parser.parse_args()
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def load(index: int) -> bytes:
        raw = read_d00_entry(arc, entries, index)
        return decompress_segs(raw) if raw.startswith(b"segs") else raw

    def load_par(index: int) -> bytes:
        return next(raw for _, raw in resources(load(index)) if raw.startswith(b"PAR\x02"))

    reference = {
        "top_color": varying_swatches([next(iter(par_textures(load_par(2599 + i)).values())) for i in range(6)]),
        "top_e_color": varying_swatches([next(iter(par_textures(load_par(2635 + i)).values())) for i in range(6)]),
        "bottom_color": varying_swatches([next(iter(par_textures(load_par(2677 + i)).values())) for i in range(6)]),
        "bottom_e_color": varying_swatches([next(iter(par_textures(load_par(2713 + i)).values())) for i in range(6)]),
    }
    boxes = cap_boxes(load)
    checked_actors = 0
    checked_variants = 0
    for actor, _ in DONORS:
        work = args.work / actor
        manifest = json.loads((work / "slots/manifest.json").read_text(encoding="utf-8"))
        colors_manifest = json.loads((work / "colors/manifest.json").read_text(encoding="utf-8"))
        entries_map = manifest["entries"]

        for bank in ("top_color", "top_e_color", "bottom_color", "bottom_e_color"):
            if colors_manifest["banks"][bank + ".par"]["colors"] != [list(c) for c in reference[bank]]:
                raise ValueError(f"{actor}: color option order changed for {bank}")
            textures = par_textures((work / "colors" / (bank + ".par")).read_bytes())
            values = [data for name, data in textures.items() if name != "toontex2.gtf"]
            if len(values) != 6 or len({hashlib.sha256(v).hexdigest() for v in values}) != 6:
                raise ValueError(f"{actor}: six distinct color options missing in {bank}")

        for option in range(4):
            eye_id, shape_id = 2578 + option, 2582 + option
            for asset_id, names in ((eye_id, {f"eye_color{i:02d}.gtf" for i in range(6)}),
                                    (shape_id, {f"eye_shape_color{i:02d}.gtf" for i in range(5)})):
                if str(asset_id) not in entries_map:
                    raise ValueError(f"{actor}: missing eye entry {asset_id}")
                raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
                output = decompress_segs(raw) if raw.startswith(b"segs") else raw
                if not output.startswith(b"PAR\x02"):
                    raise ValueError(f"{actor}: eye entry {asset_id} is not PAR")
                if set(par_textures(output)) != names:
                    raise ValueError(f"{actor}: eye texture names changed in {asset_id}")
                if output == load(asset_id):
                    raise ValueError(f"{actor}: eye entry {asset_id} was not replaced")
        for option in range(2):
            asset_id = 2591 + option
            if str(asset_id) not in entries_map:
                raise ValueError(f"{actor}: missing mouth entry {asset_id}")
            raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
            output = decompress_segs(raw) if raw.startswith(b"segs") else raw
            if set(par_textures(output)) != {f"mouth_color{i:02d}.gtf" for i in range(5)} | {"toontex2.gtf"}:
                raise ValueError(f"{actor}: mouth textures changed in {asset_id}")
            if output == load(asset_id):
                raise ValueError(f"{actor}: mouth entry {asset_id} was not replaced")
            for name, texture in par_textures(output).items():
                if name.startswith("mouth_color"):
                    if gtf_info(texture)[2] != 0x87:
                        raise ValueError(f"{actor}: mouth must be DXT3")
                    if option == 0:
                        natural = par_textures((work / "colors/mouth.par").read_bytes())[name]
                        if texture != convert_gtf_format(natural, 0x87):
                            raise ValueError(f"{actor}: natural lips changed in {name}")
                    else:
                        lip_pixels, background = lip_mask_stats(texture)
                        if len(lip_pixels) < 10:
                            raise ValueError(f"{actor}: lipstick missing in {name}")

        styles = {}
        for asset in entries_map:
            asset_id = int(asset)
            if 2770 <= asset_id <= 2817:
                style = (asset_id - 2770) // 6
                variant = (asset_id - 2770) % 6
                styles.setdefault(style, set()).add(variant)
        if any(variants != set(range(6)) for variants in styles.values()):
            raise ValueError(f"{actor}: incomplete hair variant set {styles}")
        for style, variants in styles.items():
            for variant in variants:
                asset_id = 2770 + 6 * style + variant
                raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
                output = decompress_segs(raw) if raw.startswith(b"segs") else raw
                if output == load(asset_id):
                    raise ValueError(f"{actor}: hair {asset_id} was not replaced")
                if variant:
                    box = boxes[variant - 1]
                    min_x, max_x, min_y, max_y, min_z, max_z = box
                    half_x = max(abs(min_x), abs(max_x))
                    pmd = members(output)[0]
                    rig = Rig(pmd)
                    points = np.concatenate([
                        Mesh(record, rig).positions for record in records(pmd)[b"PME\x01"]
                        if Mesh(record, rig).kind == 0x187
                    ])
                    inside = points[(np.abs(points[:, 0]) <= half_x * 1.25)
                                    & (points[:, 2] >= min_z - 4.0) & (points[:, 2] <= max_z + 4.0)]
                    if len(inside) and float(inside[:, 1].max()) > max_y - 1.5:
                        raise ValueError(f"{actor}: hair {asset_id} pokes through cap {variant-1}")
                    checked_variants += 1
        clothing_entries = sum(1 for entry in entries_map.values()
                               if "color option" in entry["description"])
        if clothing_entries != 24:
            raise ValueError(f"{actor}: expected 24 clothing color entries, got {clothing_entries}")

        # Face slots must use a recolored donor skin atlas in the template format.
        for asset_id in range(2586, 2591):
            raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
            output = decompress_segs(raw) if raw.startswith(b"segs") else raw
            par = next(member for member in members(output) if member.startswith(b"PAR\x02"))
            texture = par_textures(par)["face.gtf"]
            if gtf_info(texture)[2] != 0x88 or gtf_info(texture)[4:6] != (256, 256):
                raise ValueError(f"{actor}: face slot {asset_id} has wrong skin atlas format/size")
        for asset_id in (2591, 2592):
            raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
            output = decompress_segs(raw) if raw.startswith(b"segs") else raw
            for name, texture in par_textures(output).items():
                if name.startswith("mouth_color") and gtf_info(texture)[2] != 0x87:
                    raise ValueError(f"{actor}: mouth slot {asset_id} expected DXT3 template format")
        # Base must carry the generated skin underlayer for limbs hidden by clothes.
        raw = (work / "slots/2577.bin").read_bytes()
        output = decompress_segs(raw) if raw.startswith(b"segs") else raw
        pmd = members(output)[0]
        rig = Rig(pmd)
        skin_faces = 0
        for record in records(pmd)[b"PME\x01"]:
            mesh = Mesh(record, rig)
            if not (mesh.vertices[:, 12:16].copy().view(">f4") == 1).all():
                raise ValueError(f"{actor}: invalid homogeneous position in base")
            if mesh.kind == 0x187:
                skin_faces += sum(len(faces) for material, faces in mesh.draws
                                  if "skin" in binding_for(records(pmd)[b"PMA\x01"][material],
                                                           records(pmd)[b"PTE\x01"]))
        if skin_faces < 5000:
            raise ValueError(f"{actor}: base skin underlayer missing ({skin_faces} skin faces)")
        seam = manifest.get("neck_seam")
        if not seam or seam.get("ring_vertices") != 24:
            raise ValueError(f"{actor}: neck seam metadata missing")
        for key in ("max_boundary_position_error", "max_boundary_weight_error",
                    "max_boundary_normal_error"):
            if float(seam.get(key, 1.0)) > 1e-6:
                raise ValueError(f"{actor}: neck seam mismatch {key}={seam.get(key)}")
        if seam.get("boundary_bones") != ["Bip01_Neck", "Bip01_Head"] or seam.get("boundary_weights") != [0.5, 0.5]:
            raise ValueError(f"{actor}: unexpected neck seam weights")
        check_seam_ring(pmd, rig, seam)
        base_mouth = None
        for member in members(output):
            if member.startswith(b"PAR\x02"):
                textures = par_textures(member)
                if "mouth_color.gtf" in textures:
                    base_mouth = textures["mouth_color.gtf"]
        if base_mouth is None:
            raise ValueError(f"{actor}: base mouth atlas missing")
        default = par_textures(decompress_segs((work / "slots/2591.bin").read_bytes()))["mouth_color00.gtf"]
        painted = par_textures(decompress_segs((work / "slots/2592.bin").read_bytes()))["mouth_color00.gtf"]
        if base_mouth != default or painted == default:
            raise ValueError(f"{actor}: base must be natural and second slot painted")
        shoe_entries = [int(asset) for asset in entries_map if 2764 <= int(asset) <= 2769]
        if len(shoe_entries) != 1:
            raise ValueError(f"{actor}: expected one shoe model entry, got {shoe_entries}")
        for asset_id in shoe_entries:
            raw = (work / "slots" / f"{asset_id}.bin").read_bytes()
            output = decompress_segs(raw) if raw.startswith(b"segs") else raw
            pmd = members(output)[0]
            shoe_rig = Rig(pmd)
            section = records(pmd)
            sides = {1: False, -1: False}
            sole = {1: 1e9, -1: 1e9}
            for record in section[b"PME\x01"]:
                mesh = Mesh(record, shoe_rig)
                if mesh.kind != 0x187:
                    continue
                for material, faces in mesh.draws:
                    if binding_for(section[b"PMA\x01"][material],
                                   section[b"PTE\x01"]) != "shoes_color":
                        continue
                    points = mesh.positions[np.unique(faces)]
                    for sign in (1, -1):
                        side_points = points[points[:, 0]*sign > 0]
                        if len(side_points):
                            sides[sign] = True
                            sole[sign] = min(sole[sign], float(side_points[:, 1].min()))
            if not all(sides.values()):
                raise ValueError(f"{actor}: shoe {asset_id} missing a side")
            for sign in (1, -1):
                if abs(sole[sign]) > 0.005:
                    raise ValueError(f"{actor}: shoe {asset_id} side {sign} not grounded ({sole[sign]})")
        for blocked in range(2749, 2764):
            if str(blocked) in entries_map:
                raise ValueError(f"{actor}: unexpected MC accessory candidate {blocked}")
        if actor != "alice":
            accessories = manifest.get("accessories")
            if not accessories or not accessories.get("present_in_full_model"):
                raise ValueError(f"{actor}: accessory audit missing")
        checked_actors += 1
        print(f"{actor}: {len(entries_map)} slots, eye/mouth/hair/cap and six-color order OK")
    print(f"PASS: {checked_actors} profiles; {checked_variants} cap-fitted hair variants; "
          "attribute clothing palettes preserve MC option order")


if __name__ == "__main__":
    main()
