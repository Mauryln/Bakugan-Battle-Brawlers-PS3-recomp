# Bakugan Save Editor

Herramienta **opcional** para editar el save `PLAYER.BIN` de *Bakugan: Battle
Brawlers* (PS3 `BLES00758` / `BLUS30356`) en el recomp.

No forma parte del recomp ni de su build: cada usuario lo ejecuta o compila por
su cuenta.

## Que edita

`PLAYER.BIN` esta en texto plano (firma `BKN\0`, big-endian). Offsets
verificados contra saves del propio juego y la tabla `BakuganParam` del
`EBOOT.elf`:

| Offset | Tipo | Campo |
|---|---|---|
| `0x27DC` | 188 bytes | **Cartas**: 0/1 por carta (6 grupos: 36/32/31/25/28/36) |
| `0x2AAC` | u32 | BP totales acumulados |
| `0x2AB0` | u32 | BP actuales (los que gasta la tienda) |
| `0x2FF` | 20 B x 471 | **Bakugan**: especie, atributo, G, 5 stats, nivel |
| `0x00C4` | utf-16-be | Nombre del perfil (solo lectura) |

Registro de Bakugan (20 bytes):

```
+0  especie (u8)
+4  atributo (0=Pyrus 1=Aquos 2=Subterra 3=Haos 4=Darkus 5=Ventus)
+5  G-Power (u16 BE)
+8  stats 1..5 (u8, 10..50)
+13 nivel/flag
```

El cuerpo no lleva checksum: saves con cuerpos identicos solo difieren en la
marca aleatoria de cabecera (`0x07`/`0x14`), asi que editar no invalida el
archivo. Aun asi, siempre se crea un respaldo automatico.

## Funciones

- **Puntos BP**: editar BP actuales y total acumulado.
- **Bakugan**: tabla de los Bakugan poseidos (especie, atributo, G, stats,
  nivel) con filtro por atributo y botones para poner stats a 50 (por seleccion
  o todos).
- **Desbloquear**: (experimental y deshabilitado) el juego solo define nombre y
  modelo para una parte del roster; inyectar combinaciones no soportadas crea
  entradas `COM_BNAME_XX_DUMMY`. Queda solo "Añadir 1 de prueba". Para el resto,
  compra en la tienda moddeada.
- **Cartas**: muestra `X/188`. El desbloqueo masivo esta deshabilitado: algunos
  slots no tienen nombre valido y salen como `COM_CNAME_XX_DUMMY`.
- **Avanzado**: snapshots del save y comparacion byte a byte (util para
  comprobar compras/desbloqueos).

## Uso (sin compilar)

Requiere Python 3.8+ con Tkinter (incluido en el instalador oficial de
Windows).

```bat
run.cmd
```

1. Cierra el juego antes de aplicar cambios.
2. El editor detecta `%LOCALAPPDATA%\BakuganRecomp\dev_hdd0\home\00000001\savedata\*\PLAYER.BIN`.
3. Aplica el cambio; se crea `PLAYER.BIN.bak-AAAAMMDD-HHMMSS`.
4. Abre el juego y comprueba la tienda/coleccion.

CLI:

```bat
py -3 bakugan_save_editor.py --print
py -3 bakugan_save_editor.py --set 9999999
py -3 bakugan_save_editor.py --unlock-one
py -3 bakugan_save_editor.py --max-stats
```

`--unlock-bakugan` y `--unlock-cards` siguen existiendo pero exigen
`--accept-dummies`: pueden crear entradas que el juego muestra como
`COM_*_DUMMY`.

`--file RUTA` permite trabajar sobre otra copia del save.

## Compilar un .exe (opcional)

```bat
build_exe.cmd
```

Genera `dist\BakuganSaveEditor.exe` con PyInstaller.

## Pruebas

```bat
py -3 bakugan_save_editor.py --selftest
```

Verifica lectura/escritura, stats, alta de los 241 Bakugan, desbloqueo de las
188 cartas, respaldo, rango de valores y firma sobre un archivo temporal. No
toca ningun save real.

## Aviso

- Si `BakuganRecomp.exe` esta abierto, el editor bloquea la escritura: el juego
  puede sobrescribir el save al salir.
- El partner (Leonidas) se guarda aparte y **no** se modifica.
- El album de Bakugan del juego usa una lista fija distinta del roster del mod;
  algunas variantes añadidas pueden no contarse en el album aunque la tienda
  moddeada las venda.
- Herramienta sin relacion con los desarrolladores del juego.
