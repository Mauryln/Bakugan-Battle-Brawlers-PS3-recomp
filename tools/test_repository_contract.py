"""Check public documentation links and launch scripts without proprietary inputs."""
from pathlib import Path
import json
import re
from urllib.parse import unquote, urlsplit


def main():
    root = Path(__file__).resolve().parent.parent
    documents = ["README.md", "README.es.md", "CONTRIBUTING.md",
                 "bakugan-recomp/README.md", "docs/BUILD_FROM_SOURCE.md",
                 "docs/PROJECT_GUIDE.md",
                 "docs/HUD_START_BUG.md", "docs/DEFECTOS_Y_INSTALADOR.md",
                 "docs/MODDING_GUIDE.md", "docs/MODS_DEV.md", "docs/MODS_CATALOG_GIT.md",
                 "docs/RELEASE_1.5.2.md", "docs/RELEASE_1.5.2.5.md", "docs/RELEASE_1.5.2.7.md",
                 "docs/RELEASE_1.5.2.9.md", "docs/RELEASE_1.5.3.md", "docs/RELEASE_1.5.3.1.md", "docs/LAUNCHER.md",
                 "docs/RELEASE_1.5.1.1.md", "docs/RELEASE_1.5.1.md"]
    failures = []
    for name in documents:
        document = root / name
        text = re.sub(r"```.*?```", "", document.read_text(encoding="utf-8"), flags=re.S)
        targets = re.findall(r"\]\(([^\s)]+)\)", text)
        targets += re.findall(r'(?:href|src)="([^"]+)"', text)
        for target in targets:
            parsed = urlsplit(target)
            if parsed.scheme or parsed.netloc or not parsed.path:
                continue
            if not (document.parent / unquote(parsed.path)).is_file():
                failures.append(f"{name}: missing {target}")
    for name in ("BakuganBrawlers.cmd", "tools/play.ps1", "tools/run.ps1"):
        if not (root / name).is_file():
            failures.append(f"Missing entry point: {name}")
    manifest = json.loads((root / "recomplauncher.json").read_text(encoding="utf-8"))
    settings = {item["id"]: item for item in manifest["settings"]}
    initial = manifest["config"][0]["new"]
    for item in settings.values():
        for key, value in item.get("defaults", {}).items():
            if initial.get(key) != value:
                failures.append(f"{item['id']}: inconsistent initial value for {key}")
    key = "Input/ToggleSteerRolling"
    steer = settings.get("toggle_steer_rolling", {})
    if (steer.get("defaults") != {key: "0"} or
            [c["set"] for c in steer.get("choices", [])] != [{key: "0"}, {key: "1"}]):
        failures.append("Store must default to holding R2 and offer toggle steering")
    for legacy in ("Input/MouseLook", "Input/MouseLeftCross"):
        if legacy in json.dumps(manifest["settings"]):
            failures.append(f"Legacy control exposed in Store: {legacy}")
    if not any(c.get("args") == ["--launcher"] for c in settings.get("native_launcher", {}).get("choices", [])):
        failures.append("Missing launcher access for controller mapping")
    options = {option["id"]: option for option in manifest["prepare"]["options"]}
    if options.get("save_editor", {}).get("os") != ["windows"]:
        failures.append("AppRun cannot install save_editor")
    if options.get("ds_music", {}).get("os") == ["windows"]:
        failures.append("AppRun now installs ds_music on Linux")
    if manifest.get("mods") is not False:
        failures.append("Store must not manage mods in its own folder; declare mods: false")
    apprun = (root / "tools/linux/AppRun").read_text(encoding="utf-8")
    for flag in ("--ds-music", "--ds-music-sha256", "--ds-music-dir"):
        if flag not in apprun:
            failures.append(f"AppRun missing {flag}")
    mojibake = ("\u00c3\u00b1", "\u00c3\u00a7", "\u00c3\u00aa", "\u00e2\u20ac\u201d",
                "\u00c2\u00b7", "\u00e2\u2013")
    utf8_sources = [
        "bakugan-recomp/launcher.cpp", "bakugan-recomp/launcher_theme.cpp",
        "bakugan-recomp/launcher_plugins.cpp", "bakugan-recomp/launcher_theme.h",
        "bakugan-recomp/launcher_plugins.h", "bakugan-recomp/player_config.cpp",
        "bakugan-recomp/mod_catalog.h",
        "tools/tests/launcher_plugins_test.cpp",
        "tools/tests/fixtures/launcher_test_locale.cpp",
    ]
    for name in utf8_sources:
        try:
            text = (root / name).read_bytes().decode("utf-8")
        except UnicodeDecodeError:
            failures.append(f"{name}: not valid UTF-8")
            continue
        for pattern in mojibake:
            if pattern in text:
                failures.append(f"{name}: mojibake sequence {pattern!r}")
    cmake = (root / "bakugan-recomp/CMakeLists.txt").read_text(encoding="utf-8")
    if not re.search(r"target_compile_options\(BakuganLauncher\b[^)]*/utf-8", cmake):
        failures.append("BakuganLauncher must be compiled with /utf-8")
    arena_sources = [
        "bakugan-recomp/plugins/arena_continua/arena_motion.cpp",
        "bakugan-recomp/plugins/arena_continua/arena_motion.h",
        "bakugan-recomp/plugins/arena_continua/arena_overlay.cpp",
        "bakugan-recomp/plugins/arena_continua/arena_overlay.h",
        "bakugan-recomp/plugins/arena_continua/arena_profiles.hpp",
        "bakugan-recomp/plugins/arena_continua/arena_field_idle.hpp",
        "bakugan-recomp/plugins/arena_continua/arena_runtime.cpp",
        "bakugan-recomp/plugins/arena_continua/arena_runtime.h",
        "bakugan-recomp/plugins/arena_continua/plugin.cpp",
        "bakugan-recomp/plugins/arena_continua/mod.json",
        "tools/tests/arena_motion_test.cpp", "tools/package_arena.py",
    ]
    for name in arena_sources:
        try:
            (root / name).read_bytes().decode("utf-8")
        except (OSError, UnicodeDecodeError) as exc:
            failures.append(f"{name}: missing or not valid UTF-8 ({exc})")
    manifest = json.loads((root / "bakugan-recomp/plugins/arena_continua/mod.json")
                          .read_text(encoding="utf-8"))
    if (manifest.get("kind") != "plugin" or manifest.get("targets") != ["game"] or
            manifest.get("api_version") != 1 or "game_api_version" in manifest):
        failures.append("Arena Continua must be an in-process game plugin on ABI v1")
    catalog = json.loads((root / "tools/mods_catalog.json").read_text(encoding="utf-8"))
    arena = next((m for m in catalog["mods"] if m.get("id") == "arena_continua"), None)
    if (not arena or arena.get("kind") != "plugin" or not arena.get("url") or
            not arena.get("page") or arena.get("b2_url")):
        failures.append("Arena Enhancement must be published on GitHub without B2")
    if failures:
        raise SystemExit("\n".join(failures))
    print("PASS: maintained documentation links, game entry points and Store defaults")


if __name__ == "__main__":
    main()
