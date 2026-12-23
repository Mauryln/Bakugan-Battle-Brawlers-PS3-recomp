"""Build the offline Anime Cards pack (two styles + previews)."""
from pathlib import Path
from PIL import Image

from build_button_prompts import (
    decode_rsx_level0, decompress_segs, fnv1a64_tex, parse_par_gtfs, read_paa_entries,
)

ROOT = Path(__file__).resolve().parents[1]
GAME = ROOT / "game/PS3_GAME/USRDIR"
SOURCE = ROOT / "360-data/Cards"
OUTPUT = ROOT / "bakugan-recomp/assets/launcher/cards"
BACK = "e6e82b363d233698"
FRONT = "0ef18737970963bd"
ATLASES = {
    "anime_cards": {
        "spani/game/game.dat": ("g_256.gtf", "25393db6aded1ec1", [(0, 0, 225, 300), (1, 303, 114, 453)]),
        "spani/card/card.dat": ("card_256.gtf", "2bbd13b42d56256f", [(270, 11, 495, 311)]),
    },
    "hd_anime_card_back_design": {
        "spani/game/game.dat": ("g_256.gtf", "25393db6aded1ec1", [(0, 0, 225, 300), (1, 303, 114, 453)]),
        "spani/card/card.dat": ("card_256.gtf", "2bbd13b42d56256f", [(270, 11, 495, 311)]),
    },
}


def read_atlases():
    entries = read_paa_entries(GAME / "D00.BIN")
    with (GAME / "D00.ARC").open("rb") as arc:
        for archive, (name, key, boxes) in ATLASES["anime_cards"].items():
            entry = next(e for e in entries if e.name == archive)
            arc.seek(entry.arc_offset)
            data = decompress_segs(arc.read(entry.arc_size))
            w, h, fmt, raw = parse_par_gtfs(data)[name]
            if fnv1a64_tex(raw, w, h, fmt) != int(key, 16):
                raise ValueError(f"Unexpected PS3 atlas: {name}")
            yield key, decode_rsx_level0(raw, w, h, fmt), boxes


def build_hd_front(dest: Path):
    src = Image.open(SOURCE / "hd_anime_card_back_design" / "front desing.png").convert("RGBA")
    height = 505 * 2
    width = round(src.width * height / src.height)
    card = src.resize((width, height), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (1024, 1024), (0, 0, 0, 255))
    canvas.paste(card, (6, 2))
    canvas.save(dest)


def build():
    atlases = list(read_atlases())
    for style in ("anime_cards", "hd_anime_card_back_design"):
        src = SOURCE / style
        dest = OUTPUT / style
        dest.mkdir(parents=True, exist_ok=True)
        back = Image.open(src / "tex1_512x512_badb1727b4d8745c_14.png").convert("RGBA")
        # The runtime requires integer scaling. Both source packs use 4.5x.
        back.resize((2048, 2048), Image.Resampling.LANCZOS).save(dest / f"{BACK}.png")
        back.crop((0, 0, 1728, 2304)).resize((300, 400), Image.Resampling.LANCZOS).save(
            OUTPUT / f"{style}.png")
        if style == "anime_cards":
            front = Image.open(src / "tex1_512x512_b8f6a783fbd3de68_14.png")
            front.convert("RGBA").save(dest / f"{FRONT}.png")
        else:
            build_hd_front(dest / f"{FRONT}.png")
        sprite = Image.open(src / "tex1_256x256_7bbffae371b2074f_14.png").convert("RGBA")
        sprite = sprite.crop(sprite.getbbox())
        for key, atlas, boxes in atlases:
            result = atlas.resize((atlas.width * 4, atlas.height * 4), Image.Resampling.LANCZOS)
            for x, y, right, bottom in boxes:
                size = ((right - x) * 4, (bottom - y) * 4)
                result.paste(sprite.resize(size, Image.Resampling.LANCZOS), (x * 4, y * 4))
            result.save(dest / f"{key}.png")
        for key in (BACK, FRONT, "25393db6aded1ec1", "2bbd13b42d56256f"):
            if not (dest / f"{key}.png").is_file():
                raise FileNotFoundError(dest / f"{key}.png")


if __name__ == "__main__":
    build()
