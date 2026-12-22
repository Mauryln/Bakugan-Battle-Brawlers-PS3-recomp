# Female MC · Fase 3 (BLES00758)

Se procesaron los **7 bancos `gv_hero.pas`** del protagonista masculino y sus
28 clips de combate. Los archivos de trabajo mantienen tamaño, offsets,
cabeceras y número exacto de muestras; solo cambia el payload PS-ADPCM.
La escucha en el juego y la integración en el overlay D00 quedan para la
Fase 5; no se modificó ningún archivo original del disco.

## Reproducción

```powershell
python tools/build_female_mc_voices.py
python tools/test_female_mc_voices.py
python -m compileall -q tools
python tools/test_repository_contract.py
```

El generador lee `D00.BIN`/`D00.ARC` en modo lectura y escribe:

- `mods/female-mc/work/voices/<idioma>/gv_hero.pas` (7 bancos)
- `mods/female-mc/work/voices/manifest.json` (hashes, muestras, picos y SNR)
- `analysis/female_mc/voices/<idioma>_<evento>_{before,after}.wav` (56 WAV)

Los parámetros por defecto son `--pitch-semitones 4.0`,
`--formant-ratio 1.15` y `--ceiling-db -1.0`. Se pueden cambiar sin tocar el
código para revisar la voz antes de la Fase 5.

## Formato exacto de `gv_hero.pas`

Cada banco es un contenedor `PAR\x02` con 4 clips `SNDP`:

| Campo | Valor |
| --- | --- |
| Cabecera PAR | `0x100` bytes; `PAR\x02` en `+0`, u32 BE `2` en `+4`, `count=4` en `+8`, bytes `02 00 00 00` en `+0xc` |
| Offsets PAR | 4 u32 BE en `+0x10`, alineados a `0x80`; primer datos en `0x100` |
| Nombres PAR | 4 cadenas de 32 bytes en `+0x20`: `VO_BATTLE_{AB,CB,FO,GS}_HERO.vag` |
| Bloque SNDP | Cabecera de 48 bytes: `SNDP`, `0`, `0x10000`, `0x10000`, `sample_rate`, `data_bytes`, `0`, `0`, nombre de 16 bytes (`VO_BATTLE_*_HER`) |
| Códec | PS-ADPCM/VAG mono; bloques de 16 bytes = 28 muestras |
| Bloque ADPCM | byte 0 = `predictor<<4 | shift`; byte 1 = flag; 14 bytes = 28 nibbles de 4 bits |
| Coeficientes | `(0,0)`, `(60,0)`, `(115,-52)`, `(98,-55)`, `(122,-60)` para predictores 0..4 |
| Frecuencia | Inglés 44100 Hz; alemán, francés, español, italiano, neerlandés y sueco 32000 Hz |
| Canales | 1 (mono) |
| Bitrate | ≈4,57 bits/muestra: 201,6 kbit/s a 44,1 kHz y 146,3 kbit/s a 32 kHz |
| Relleno | `data_bytes` múltiplo de 16; cola de ceros hasta alinear cada entrada a `0x80` |

Cada clip empieza con un bloque ADPCM silencioso de 28 muestras y conserva un
flag VAG `1` en un bloque intermedio (distinta posición por clip), que se
mantiene en el mismo bloque al re-codificar. El límite mayor es el clip `AB`
inglés con 42.080 bytes de payload en un banco de 120.320 bytes; los bancos
ocupan entre 79.360 y 120.320 bytes.

Los 28 clips pertenecen al protagonista: los 4 nombres de cada banco son
`VO_BATTLE_{AB,CB,FO,GS}_HERO`, sin clips de otros personajes.

### Offsets y tamaños PAL

| Idioma | D00 | Bytes banco | Offsets de los 4 clips | Rate | Payload bytes (AB/CB/FO/GS) |
| --- | ---: | ---: | --- | ---: | --- |
| english | 2131 | 120320 | `0x100, 0xa600, 0xe080, 0x15200` | 44100 | 42080, 14864, 28960, 33744 |
| german | 2149 | 86912 | `0x100, 0x7a80, 0xa180, 0xef00` | 32000 | 31056, 9840, 19776, 25632 |
| french | 2167 | 79360 | `0x100, 0x7000, 0x9500, 0xde00` | 32000 | 28368, 9424, 18528, 22464 |
| spanish | 2185 | 88960 | `0x100, 0x8080, 0xaa00, 0xfb00` | 32000 | 32480, 10496, 20608, 24592 |
| italian | 2203 | 92160 | `0x100, 0x7880, 0xa780, 0xf480` | 32000 | 30544, 11904, 19584, 29424 |
| dutch | 2221 | 84736 | `0x100, 0x7c00, 0xa900, 0xf700` | 32000 | 31360, 11392, 19856, 21424 |
| swedish | 2239 | 83968 | `0x100, 0x7400, 0x9a00, 0xea80` | 32000 | 29360, 9648, 20448, 23840 |

## Pipeline de voz

1. Se decodifica cada clip a PCM mono de 16 bits y se conserva su longitud
   exacta de `bloques × 28` muestras.
2. **Pitch:** re-muestreo Lanczos de 16 taps por un factor
   `2^(4/12) = 1,2599`, seguido de estiramiento WSOLA que devuelve exactamente
   el número de muestras original. El resultado eleva el tono sin cambiar la
   duración.
3. **Formants:** el re-muestreo ya eleva los formantes en el mismo factor de
   pitch; se corrige el envolvente espectral mediante STFT y cepstrum con un
   factor relativo `1,15 / 1,2599 = 0,9128`, conservando la fase. Así el
   formante final queda en `×1,15` independientemente del pitch.
4. **Nivel:** se iguala el RMS activo al original y se aplica un limitador con
   lookahead a `-1,0 dBFS`. Tras codificar se comprueba el pico decodificado y
   se ajusta la ganancia iterativamente hasta que quede por debajo de 29.203
   (enteros de 16 bits), evitando clipping en el limitador del juego.
5. **Re-codificación:** encoder PS-ADPCM cerrado con selección de predictor y
   shift por bloque, conservando el byte de flag original de cada bloque. El
   número de bloques y bytes no cambia.
6. **Empaquetado:** se reconstruye el `PAR` con la misma cabecera, nombres,
   offsets y rellenos; solo se sustituyen los bytes de payload de los 4 clips.

Picos decodificados máximos por banco: inglés 29111, alemán 29181, francés
29108, español 29174, italiano 28889, neerlandés 29166 y sueco 29203. El SNR
del ADPCM re-codificado respecto al PCM transformado queda entre 24,1 y 32,2 dB
según el clip; el detalle por clip está en `manifest.json`.

## Verificación offline

`tools/test_female_mc_voices.py` comprueba los 7 bancos y 56 WAV:

- tamaño de banco idéntico al original y solo cambian los rangos de payload;
- cabecera PAR, nombres, offsets, cabeceras SNDP, flags y rellenos intactos;
- número exacto de muestras decodificadas y bloque inicial silencioso;
- pico decodificado bajo el techo de `-1 dBFS`;
- hashes de origen/salida y correspondencia de los WAV antes/después.

Resultados: `test_female_mc_voices.py` PASS, `compileall` PASS y
`test_repository_contract.py` PASS. No se ha ejecutado el juego ni se ha
probado el reemplazo dentro del motor de audio; esa comprobación y la
correspondencia NTSC-U con `BLUS30356` siguen pendientes de la Fase 5.
