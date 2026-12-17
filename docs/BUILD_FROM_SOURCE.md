# Building from Source (Windows x64)

This guide covers reproducing the **v1.5.2.9** Windows x64 build of **Bakugan: Battle Brawlers** from your own legally dumped PS3 disc (`BLES00758` PAL / EU, or `BLUS30356` NTSC-U / US).

No copyrighted game binaries, disc images, encryption keys, or generated PPU/SPU lift sources are distributed in this repository.

> [!NOTE]
The toolkit base and lift commands remain unchanged since v1.5.2. For v1.5.2.9 use the consolidated v1.5.2.5 patch followed by 0123 through 0130 in order on a fresh toolkit checkout.

---

## 1. Windows Build Prerequisites

- **Visual Studio 2022** (or Build Tools for Visual Studio 2022) with:
  - **Desktop development with C++** (provides MSVC x64 `link.exe` and the **Windows 10/11 SDK** for D3D12, DXGI, D3DCompiler, Media Foundation, GDI+, WinMM, and DbgHelp).
  - **C++ Clang Compiler for Windows** (`Microsoft.VisualStudio.Component.VC.Llvm.Clang`, providing `clang-cl.exe`). Standard MSVC `cl.exe` is **not** supported because the runtime and lifted code require `__int128`, `__atomic_*`, and `__builtin_bswap*`.
- **CMake >= 3.23** and **Ninja**.
- **Git** (for cloning `ps3recomp` and applying the consolidated patch).
- **Python 3.10+** with the toolkit's Python dependencies (`pycryptodome`, `capstone`, `construct`, `tabulate`, `tqdm`), installed from `ps3recomp-src\tools\requirements.txt`.
- **Internet access during the first CMake configure** (or local caches): `bakugan-recomp/CMakeLists.txt` automatically downloads and verifies by SHA-256:
  - **SDL3 3.4.20** (`SDL3-devel-3.4.20-VC.zip`; override with `-DBAKUGAN_SDL3_ROOT=<path>` if pre-downloaded).
  - **AMD FidelityFX SDK 1.1.4** (`c6efa6bf7f2027b3ec94f28578bb5965eabb9e55`).
  - **RecompAchievements SDK** (`ba51afdb16f59bd6bb3a7171a39c9b7ef2ae96f6`).
- **CPU support for default SPU SIMD flags:** x86-64 with **SSE4.1 and AVX2** (`PORT_SPU_SSE41=ON` and `PORT_SPU_AVX2=ON` by default).
- **Short repository path (Windows `MAX_PATH`):** clone the repository into a short path such as `C:\src\bakugan`. AMD FidelityFX's shader compiler (`ffx_sc.exe`) fails on deep paths exceeding 260 characters (`error: missing entry point definition`).
- **Your own decrypted game dump:** extract your disc's `PS3_GAME/` directory into `game/PS3_GAME/` and place your decrypted `EBOOT.elf` at `game/PS3_GAME/USRDIR/EBOOT.elf`.
  - Expected PAL (`BLES00758`) `EBOOT.elf` SHA-256: `2bfd1732128fa58cfbc2f1c76b46f78dfc97c0ac9bc87a2f9176bf005a06aba1`.

---

## 2. Obtain and Patch the Exact `ps3recomp` Toolkit

This port is built against **`sp00nznet/ps3recomp` commit `a6d76c895f77eb30b90a806c830544e61821b77f`** (`v0.17.0`, 2026-10-20), not upstream `master`.

Do **not** apply the numbered `patches/0001-*.patch` .. `patches/0122-*.patch` files sequentially — they are a historical per-change archive (including non-linear context, a duplicate `0058`, and the excluded experimental `0049`). Instead, apply the single consolidated patch:

```powershell
# From the repository root
git clone https://github.com/sp00nznet/ps3recomp.git ps3recomp-src
git -C ps3recomp-src checkout a6d76c895f77eb30b90a806c830544e61821b77f
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\bakugan-v1.5.2.5-ps3recomp-a6d76c89.patch
# v1.5.2.7 runtime: cutscene audio sync, shadow bias/sampling, HD pack budget
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0123-d3d12-cutscene-stall-and-audio-sync.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0124-d3d12-shadow-scale-and-bias-clamp.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0125-d3d12-hd-pack-hdp-budget-and-prompts.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0126-d3d12-shadow-samplers-targets-and-bias.patch
# v1.5.2.9 runtime
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0127-d3d12-dump-compiled-vertex-shader-by-id.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0128-d3d12-optional-dxc-guest-pairs.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0129-d3d12-repair-cutscene-shadow-gaps.patch
git -C ps3recomp-src apply --whitespace=nowarn ..\patches\0130-d3d12-display-history.patch
```

Install the toolkit's Python dependencies (recommended inside a virtual environment):

```powershell
python -m pip install -r ps3recomp-src\tools\requirements.txt
```

---

## 3. Generate the European (`BLES00758`) Lifts

Run the following verified commands from the repository root with your decrypted PAL `EBOOT.elf` at `game\PS3_GAME\USRDIR\EBOOT.elf`:

```powershell
# 1. Analyze ELF functions and HLE imports -> analysis/
python ps3recomp-src\tools\ppu_loader.py game\PS3_GAME\USRDIR\EBOOT.elf -o analysis

# 2. Lift PPU code (15,682 functions across 16 translation units) -> bakugan-recomp/recompiled/
#    --code-end 0x554488 stops before the import stubs and .rodata so asset data
#    is not promoted to functions.
python ps3recomp-src\tools\ppu_lifter.py game\PS3_GAME\USRDIR\EBOOT.elf `
    --functions analysis\EBOOT.functions.json `
    --hle-stubs analysis\EBOOT.imports.json `
    --code-end 0x554488 `
    --chunks 16 `
    --output bakugan-recomp\recompiled

# 3. Generate the HLE NID -> handler table (optional: CMake also generates this if absent)
python ps3recomp-src\tools\gen_hle_nids.py --all --out bakugan-recomp\recompiled\ppu_hle_nids.cpp

# 4. Extract the 5 embedded SPU ELFs -> analysis/spu_eboot/
python ps3recomp-src\tools\extract_spu_images.py game\PS3_GAME\USRDIR\EBOOT.elf -o analysis\spu_eboot

# 5. Lift SPU workloads + generate workload registry -> bakugan-recomp/spu/
python ps3recomp-src\tools\build_spu_workloads.py `
    --images analysis\spu_eboot `
    --lifted bakugan-recomp\spu `
    --out bakugan-recomp\spu\spu_workloads.c `
    --register-fn bakugan_spu_register_all `
    --title bakugan `
    --constructor

# 6. Lift the 2 MultiStream audio overlays at runtime LS base 0x32D80 -> bakugan-recomp/spu/
python tools\build_audio_overlays.py
```

After step 6, `bakugan-recomp\spu\` should contain the five `spu_000*` directories, `audio_pcm/`, `audio_mix/`, `spu_workloads.c`, and `spu_audio_overlays.c`.

> [!TIP]
> **NTSC-U (`BLUS30356`):** The 5 embedded SPU ELFs are byte-for-byte identical between EU and US, so `bakugan-recomp\spu\` can be reused. See [docs/NTSCU_BLUS30356.md](NTSCU_BLUS30356.md) for the US PPU lift (`--code-end 0x5543F4`) and `-DBAKUGAN_REGION=US` build command.

---

## 4. Configure and Build (Release `/O2`)

Open an **x64 Native Tools Command Prompt for VS 2022** (or initialize `vcvars64.bat` in PowerShell so `INCLUDE`, `LIB`, and `link.exe` are in the environment), then run from the repository root:

```powershell
$clangCl = "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe"
# Adjust Edition (Community / Professional / Enterprise / BuildTools) if needed.

cmake -S bakugan-recomp -B bakugan-recomp\build -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_COMPILER="$clangCl" `
    -DCMAKE_CXX_COMPILER="$clangCl" `
    -DPS3RECOMP_DIR="$PWD\ps3recomp-src" `
    -DRECOMP_DIR="$PWD\bakugan-recomp\recompiled" `
    -DSPU_DIR="$PWD\bakugan-recomp\spu"

ninja -C bakugan-recomp\build
```

- Always build **Release** (`/O2`) when testing gameplay or performance.
- The first build compiles 16 large lifted PPU files (`ppu_recomp_000.cpp` .. `ppu_recomp_015.cpp`) plus FidelityFX shaders and takes several minutes; subsequent incremental builds with `ninja -C bakugan-recomp\build` are fast.
- Outputs are written to `bakugan-recomp\build\`: `BakuganRecomp.exe`, `BakuganLauncher.exe`, `SDL3.dll`, the FidelityFX DLLs, `shaders\present.hlsl`, and `assets\`.

---

## 5. Run

Launch from the repository root with your `game\PS3_GAME\` directory in place:

```powershell
.\BakuganBrawlers.cmd
```

Or run `bakugan-recomp\build\BakuganLauncher.exe` directly.
