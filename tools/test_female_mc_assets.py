"""Offline structural and MC-motion checks for Phase 2 working assets."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path

import numpy as np

from audit_female_mc import resources
from build_female_mc_assets import DONORS, Mesh, Rig, binding_for, records
from build_female_mc_slots import members
from build_naga_assets import decompress_segs, parse_d00_bin, read_d00_entry
from female_mc_colors import gtf_info, par_textures, rgba
from female_mc_pose import HEIGHT_SCALE, motion_tracks, pose_world, window


def read(path):
    return decompress_segs(path.read_bytes())


def pmd_members(data):
    return [raw for _, raw in resources(data) if raw.startswith(b"PMD\x01")]


def verify_model(pmd, canonical, height=1.):
    rig = Rig(pmd)
    section = records(pmd)
    for i, name in enumerate(rig.names):
        if name.startswith(("Bip01", "Bip02")):
            source = canonical.by_name[name]
            expected = np.diag([1., height, 1., 1.]) @ canonical.world[source]
            assert np.max(np.abs(rig.world[i] - expected)) < .002, name
    for record in section[b"PME\x01"]:
        mesh = Mesh(record, rig)
        assert np.max(np.abs(mesh.weights.sum(axis=1)-1)) < 2e-6
        assert all(material < len(section[b"PMA\x01"]) for material, _ in mesh.draws)
        for index in mesh.palette:
            rig.verify_inverse(index)
    return rig


def mesh_topology(pmd):
    rig = Rig(pmd)
    topology = Counter()
    uv = Counter()
    for record in records(pmd)[b"PME\x01"]:
        mesh = Mesh(record, rig)
        for material, faces in mesh.draws:
            topology[(material, mesh.kind)] += len(faces)
            if mesh.kind == 0x187:
                uv.update((material, chunk.tobytes()) for chunk in mesh.vertices[:, 24:32][faces])
    return topology, uv


def motion_stress(pmd, clips):
    rig = Rig(pmd)
    meshes = []
    for record in records(pmd)[b"PME\x01"]:
        mesh = Mesh(record, rig)
        if mesh.kind != 0x187:
            continue
        faces = np.concatenate([faces for _, faces in mesh.draws])
        edges = np.concatenate((faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]))
        edges = np.unique(np.sort(edges, axis=1), axis=0)
        lengths = np.linalg.norm(mesh.positions[edges[:, 0]]-mesh.positions[edges[:, 1]], axis=1)
        mask = lengths > .1
        meshes.append((mesh, edges[mask], lengths[mask]))

    results = {}
    for index, clip in clips.items():
        tracks = motion_tracks(clip, rig)
        begin, end = window(clip)
        ratios = []
        for time in np.linspace(begin, end, 9):
            skin = pose_world(rig, tracks, time) @ rig.inverse
            for mesh, edges, rest in meshes:
                matrix = skin[mesh.palette[mesh.indices]]
                homogeneous = np.concatenate((mesh.positions, np.ones((mesh.count, 1))), axis=1)
                posed = np.einsum("nvij,nj->nvi", matrix, homogeneous)[:, :, :3]
                posed = (posed * mesh.weights[:, :, None]).sum(axis=1)
                assert np.isfinite(posed).all()
                distance = np.linalg.norm(posed[edges[:, 0]]-posed[edges[:, 1]], axis=1)
                ratios.extend((distance/rest).tolist())
        ratio = np.asarray(ratios)
        results[str(index)] = {"channels": len(tracks), "samples": 9,
                               "p01": float(np.percentile(ratio, 1)), "p99": float(np.percentile(ratio, 99)),
                               "over_3_percent": float(100*np.mean(ratio > 3)),
                               "under_1_3_percent": float(100*np.mean(ratio < 1/3))}
    return results


def front_preview(data, width=205, height=220, slot_models=None):
    """Small flat-shaded diagnostic render, not the game's lighting or camera."""
    from PIL import Image, ImageDraw

    triangles = []
    inherited_textures = {}
    for model in slot_models or [data]:
        pmd = pmd_members(model)[0]
        par = next(raw for _, raw in resources(model) if raw.startswith(b"PAR\x02"))
        textures = {name.removesuffix(".gtf"): rgba(gtf) for name, gtf in par_textures(par).items()}
        if not inherited_textures:
            inherited_textures = textures
        rig, sections = Rig(pmd), records(pmd)
        for record in sections[b"PME\x01"]:
            mesh = Mesh(record, rig)
            if mesh.kind != 0x187:
                continue
            uv = mesh.vertices[:, 24:32].copy().view(">f4")
            for material, faces in mesh.draws:
                binding = binding_for(sections[b"PMA\x01"][material], sections[b"PTE\x01"])
                image = textures.get(binding)
                if image is None:
                    image = textures.get(binding+"_color")
                if binding == "hair":
                    image = textures.get("hair_color00")
                if binding == "shoes_color":
                    image = textures.get("shoes_color00")
                if image is None:
                    image = inherited_textures.get(binding)
                if image is None:
                    continue
                center = uv[faces].mean(axis=1) % 1.
                x = np.minimum((center[:, 0]*image.shape[1]).astype(int), image.shape[1]-1)
                y = np.minimum((center[:, 1]*image.shape[0]).astype(int), image.shape[0]-1)
                for points, color in zip(mesh.positions[faces], image[y, x]):
                    if color[3] >= 96:
                        triangles.append((points[:, 2].mean(), points, tuple(map(int, color[:3]))))
    canvas = Image.new("RGB", (width, height), (228, 232, 238))
    painter = ImageDraw.Draw(canvas)
    for _, points, color in sorted(triangles, key=lambda item: item[0]):
        painter.polygon([(width/2 + p[0]*1.27, height-12-p[1]*1.27) for p in points], fill=color)
    return canvas


def comparison_preview(path, models):
    from PIL import Image, ImageDraw

    width, height = 205, 248
    canvas = Image.new("RGB", (len(models)*width, height*2), (228, 232, 238))
    painter = ImageDraw.Draw(canvas)
    for index, (actor, original, adapted) in enumerate(models):
        for row, (label, data) in enumerate((("original", original), ("MC rig", adapted))):
            x, y = index*width, row*height
            painter.text((x+8, y+5), f"{actor} {label}", fill=(30, 30, 30))
            canvas.paste(front_preview(data, width, height-26), (x, y+22))
    path.parent.mkdir(parents=True, exist_ok=True)
    canvas.save(path)


def slot_preview(path, work):
    from PIL import Image, ImageDraw

    width, height = 205, 248
    canvas = Image.new("RGB", (len(DONORS)*width, height), (228, 232, 238))
    painter = ImageDraw.Draw(canvas)
    for style, (actor, _) in enumerate(DONORS):
        directory = work / actor / "slots"
        ids = (2577, 2586, 2770+6*style, 2593+style, 2671+style, 2764+style)
        models = [read(directory / f"{index}.bin") for index in ids]
        x = style*width
        painter.text((x+8, 5), f"{actor} MC slots", fill=(30, 30, 30))
        canvas.paste(front_preview(models[0], width, height-26, models), (x, 22))
    canvas.save(path.with_name(path.stem + "_slots.png"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--usrdir", type=Path, default=Path("game/PS3_GAME/USRDIR"))
    parser.add_argument("--work", type=Path, default=Path("mods/female-mc/work"))
    parser.add_argument("--preview", type=Path, help="Save a local flat-shaded bind-pose comparison PNG")
    args = parser.parse_args()
    entries = parse_d00_bin(args.usrdir / "D00.BIN")
    arc = args.usrdir / "D00.ARC"

    def load(index):
        return decompress_segs(read_d00_entry(arc, entries, index))

    original = pmd_members(load(2577))[0]
    canonical = Rig(original)
    clips = {index: load(index) for index in (3338, 3347, 3359)}
    summary = {"reference_mc": motion_stress(original, clips), "actors": {}}
    previews = []
    for actor, index in DONORS:
        work = args.work / actor
        full = pmd_members(read(work / "retargeted.bin"))
        assert len(full) == 2
        source_full = pmd_members(load(index))
        for before, after in zip(source_full, full):
            assert mesh_topology(before) == mesh_topology(after), actor
        for pmd in full:
            rig = verify_model(pmd, canonical)
            assert sum(name.startswith("Bip01") for name in rig.names) == 82
        slot = json.loads((work / "slots/manifest.json").read_text())
        count = 0
        for asset, entry in slot["entries"].items():
            asset_id = int(asset)
            data = read(work / "slots" / f"{asset}.bin")
            assert entries[asset_id][1] == entry["path"]
            assert hashlib.sha256(data).hexdigest() == entry["sha256"]
            source = load(asset_id)
            if source.startswith(b"PAR\x02"):
                assert list(par_textures(data)) == list(par_textures(source))
            else:
                source_parts, new_parts = members(source), members(data)
                assert len(source_parts) == len(new_parts)
                assert [part[:4] for part in source_parts] == [part[:4] for part in new_parts]
                for old, new in zip(source_parts, new_parts):
                    if old.startswith(b"PMD\x01"):
                        rig = verify_model(new, canonical, HEIGHT_SCALE)
                        assert rig.names == Rig(old).names and rig.parents == Rig(old).parents
                        for magic in (b"PMA\x01", b"PTE\x01"):
                            assert records(old)[magic] == records(new)[magic]
                    elif old.startswith(b"PAR\x02"):
                        assert list(par_textures(old)) == list(par_textures(new))
            count += 1
        for path in (work / "colors").glob("*.par"):
            colors = par_textures(path.read_bytes())
            for texture in colors.values():
                gtf_info(texture)
            values = [hashlib.sha256(data).hexdigest() for name, data in colors.items() if name != "toontex2.gtf"]
            if path.stem != "hair_combined":
                assert len(set(values)) == len(values), path
        summary["actors"][actor] = {"slots_checked": count, "motion": motion_stress(full[0], clips)}
        if args.preview:
            previews.append((actor, load(index), read(work / "retargeted.bin")))
        print(f"{actor}: {count} slots, original material tables, finite sampled MC poses", flush=True)
    report = args.work / "offline_validation.json"
    report.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    if args.preview:
        comparison_preview(args.preview, previews)
        slot_preview(args.preview, args.work)
    print(report)


if __name__ == "__main__":
    main()
