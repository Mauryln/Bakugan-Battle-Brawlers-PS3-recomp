# Bakugan: Battle Brawlers Recomp v1.5.3.1

## English

> **A sincere apology:** We are very sorry for the controller gyroscope/motion issues and Difficulty Modes bugs that slipped into v1.5.3. Thank you for your patience and reports—this hotfix resolves them immediately and updates automatically from `BakuganLauncher.exe`.

### What's fixed in v1.5.3.1

- **Nintendo Switch Pro Controller gyroscope & Shake Battle fix.** `BakuganLauncher.exe` now closes its SDL3 gamepad handle before launching `BakuganRecomp.exe`, preventing the Switch Pro hardware IMU from being powered off right after startup. Added `SDL_HINT_JOYSTICK_ENHANCED_REPORTS=1` and an automatic sensor watchdog that re-arms the IMU if packets drop to zero or freeze.
- **Corrupt / uncalibrated third-party Bluetooth PS4 IMU protection.** Controllers emitting impossible resting spikes (`|a| > 25 m/s²` or `|g| > 14 rad/s`) at startup are quarantined automatically so they cleanly fall back to Right Stick, while verified healthy controllers (Switch Pro, genuine DS4/DualSense) are never restricted.
- **SHA-256-aware auto-updater.** `BakuganLauncher.exe` now checks both the latest release tag and the release ZIP SHA-256, ensuring future hotfix re-uploads are detected reliably.
- **Difficulty Modes (`Hard` active; `Nuzlocke` & `Randomlock` gated until Mod v1.2).** **Hard** mode remains active and playable right away; **Nuzlocke** and **Randomlock** are temporarily disabled until we finish full testing and publish Challenge Mod **v1.2** on GitHub, at which point the launcher will unlock them automatically without requiring another game update.
- **Linux AppImage included.** `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-x86_64.AppImage` is now included alongside the Windows release.

### Installation

- **Windows:** Open `BakuganLauncher.exe` from v1.5.3 to update automatically in place, or extract the full ZIP and run `BakuganSetup.exe` beside the `payload` folder.
- **Linux:** Download `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-x86_64.AppImage`, mark it executable (`chmod +x`), and run it.

---

## Español

> **Pedimos disculpas sinceras:** Lamentamos mucho los fallos con el giroscopio/agitado en mandos y los modos de dificultad que se colaron en la v1.5.3. Gracias por la paciencia y los reportes: este parche de emergencia los corrige de inmediato y se instala automáticamente desde `BakuganLauncher.exe`.

### Qué corrige v1.5.3.1

- **Giroscopio y minijuego de agitar en Nintendo Switch Pro Controller.** `BakuganLauncher.exe` ahora cierra su sesión de mando SDL3 antes de lanzar `BakuganRecomp.exe`, evitando que el IMU del Switch Pro se apague justo al arrancar el juego. Además se activa `SDL_HINT_JOYSTICK_ENHANCED_REPORTS=1` y un vigilante automático que rearma el sensor si llega en cero o se congela.
- **Protección contra mandos PS4 Bluetooth con IMU corrupto o descalibrado.** Si un mando envía picos imposibles en reposo al iniciar (`|a| > 25 m/s²` o `|g| > 14 rad/s`), su IMU se desactiva automáticamente y pasa al stick derecho; los mandos sanos verificados (Switch Pro, DS4/DualSense originales) nunca se limitan.
- **Actualizador con verificación por SHA-256.** `BakuganLauncher.exe` ahora comprueba tanto la versión del último tag como el SHA-256 del paquete publicado para detectar futuros relanzamientos sin errores.
- **Modos de dificultad (`Hard` activo; `Nuzlocke` y `Randomlock` hasta el Mod v1.2).** El modo **Hard** queda activo y listo para jugar; **Nuzlocke** y **Randomlock** se desactivan temporalmente mientras terminamos de probarlos y se activarán automáticamente en el launcher en cuanto se publique la versión **1.2** del mod en GitHub.
- **Versión de Linux incluida.** Se incluye `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-x86_64.AppImage` junto a la versión de Windows.

### Instalación

- **Windows:** Abre `BakuganLauncher.exe` desde la v1.5.3 para actualizar automáticamente, o extrae el ZIP completo y ejecuta `BakuganSetup.exe` junto a la carpeta `payload`.
- **Linux:** Descarga `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-x86_64.AppImage`, dale permisos de ejecución (`chmod +x`) y ejecútalo.

---

## SHA-256 · VirusTotal

All seven Windows and Linux release files recorded **0 detections**. Each result links to its report.

Los siete archivos de la versión de Windows y Linux registraron **0 detecciones**. Cada resultado enlaza a su informe.

| File / Archivo | Bytes | SHA-256 | VirusTotal |
| --- | ---: | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-win64.zip` | 114 817 361 | `4a752a3a3776375e6d64d03d6f43251c5d6e833129e82452b584936f6ffab7f9` | [0/54](https://www.virustotal.com/gui/file/4a752a3a3776375e6d64d03d6f43251c5d6e833129e82452b584936f6ffab7f9) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.1-x86_64.AppImage` | 104 958 456 | `6521c429a3a4e7bacfc8ca88ed73a0032257e17ad86f498f4f76e2c9223d94f1` | [0/63](https://www.virustotal.com/gui/file/6521c429a3a4e7bacfc8ca88ed73a0032257e17ad86f498f4f76e2c9223d94f1) |
| `BakuganRecomp.exe` | 59 666 944 | `d9370e11deea1f90e55b19429b04873ed58782376a8cb68fb73fffe54ef0b5ca` | [0/69](https://www.virustotal.com/gui/file/d9370e11deea1f90e55b19429b04873ed58782376a8cb68fb73fffe54ef0b5ca) |
| `BakuganRecomp-US.exe` | 58 994 688 | `dd68baf1e3353ed7b5514eb94d779b67aa91e569f6436c862ec0334d5a9c854f` | [0/68](https://www.virustotal.com/gui/file/dd68baf1e3353ed7b5514eb94d779b67aa91e569f6436c862ec0334d5a9c854f) |
| `BakuganLauncher.exe` | 517 632 | `7ecc19ec6f70d842027a44960cb286907ce723b0f5d1f84f797f6c5fab7b141a` | [0/70](https://www.virustotal.com/gui/file/7ecc19ec6f70d842027a44960cb286907ce723b0f5d1f84f797f6c5fab7b141a) |
| `BakuganSetup.exe` | 78 848 | `724eefd68e63b0bbd2682c90972b563dc1afbf97c5ac8154a844523fda664b93` | [0/70](https://www.virustotal.com/gui/file/724eefd68e63b0bbd2682c90972b563dc1afbf97c5ac8154a844523fda664b93) |
| `Uninstall.exe` | 34 816 | `743fdfeb627d828831a0fddcc1b11819cbd7ffb6639e47e8a41cab32e3e0f25e` | [0/69](https://www.virustotal.com/gui/file/743fdfeb627d828831a0fddcc1b11819cbd7ffb6639e47e8a41cab32e3e0f25e) |
