# VM de referencia: EDE 1.2 y EDE 2.1 originales

Objetivo (Jose, 2026-12-11): tener el EDE original funcionando para ver cómo eran sus utilidades y cuadros de configuración, y decidir qué reutilizar o reescribir para EDE 3.0. Son entornos **X11** de consulta; no forman parte de EDE 3.0 (que es solo Wayland).

Leyenda: ✅ hecho · 🔶 en parte · ⬜ pendiente.

## Entorno
- **VM `debian-ede`** (VirtualBox): Debian 13 netinst sin escritorio, con «servidor SSH» y «utilidades estándar»; 2 CPU, 2 GB, 20 GB, VMSVGA sin 3D. SSH: `ssh -p 2223 jose@127.0.0.1` (reenvío NAT 127.0.0.1:2223 → 22; la VM de trabajo sigue en 2222).
- La consola de VirtualBox no admite pegar: todo se hace por SSH y los scripts se copian con `scp -P 2223`.
- X11: `sudo apt install -y xorg xinit xterm` y `~/.xinitrc` con `exec ~/ede-legacy/ede1/bin/startede`. **`startx` solo desde la consola de la VM** (`Xorg.wrap` rechaza a usuarios que no están en la consola: «Only console users are allowed to run the X server»).
- Prefijos: `~/ede-legacy/ede1` y `~/ede-legacy/ede21`; fuentes en `~/ede-legacy/src`.

## EDE 1.2 (2007) ✅
Script: **`tools/legacy/build-ede1.sh [--deps]`** (`PREFIX` y `WORK` configurables). Descarga solo `ede-1.x/tags/ede-1.2` y `efltk/tags/efltk-2.0.8` del espejo `github.com/edeproject/svn`, compila eFLTK y EDE con el GCC de Debian 13 e instala con RPATH (sin `LD_LIBRARY_PATH`).

Probado: en la nube con GCC 13 y 14 (Xvfb, capturas) y en la VM el 2026-12-14 (Jose: «ahora sí funciona»): edewm, eworkpanel, eiconman (fondo azul e icono Terminal), etip y los cuadros de configuración.

Arreglos que hace el script (todos necesarios con un compilador y un sistema actuales):
1. **Compilación**: C++98 permisivo, sin optimizaciones que rompen código antiguo (`-fno-strict-aliasing -fno-delete-null-pointer-checks -flifetime-dse=0 -fwrapv`); rutas de freetype2 y bibliotecas (Xft, fontconfig) que el `configure` de 2007 no encuentra; `efluid` necesita una pantalla X incluso para convertir `.fl`, así que se compila dentro de `xvfb-run`.
2. **libpng ≥ 1.5** (`Fl_Png.cpp`): accesos directos a `png_struct`/`png_info` cambiados por las funciones `png_get_*`, `png_jmpbuf` y `png_longjmp`.
3. **64 bits, `Fl_Int_List`**: guarda cada entero en un hueco de puntero (8 bytes), pero `Fl_Group::store_sizes()` (usado por `Fl_Group` y `Fl_Tile`) y `Fl_Text_Display` lo leían como `int*`. Las ventanas con `resizable()` salían **vacías** (panel de control, colores, fecha…). Arreglo: `store_sizes()` empaqueta los valores en un array de `int` real y `Fl_Text_Display` indexa la lista elemento a elemento. La causa se aisló reduciendo `ecolorconf` hasta que quitar `resizable(o)` lo arreglaba.
4. **64 bits, propiedades X de formato 32**: Xlib las pasa como arrays de `long`, y efltk (`Fl_WM.cpp`) y edewm (`Desktop.cpp`, `Netwm.cpp`) usaban `CARD32`. edewm publicaba un `_NET_WORKAREA` corrupto y eiconman dejaba el escritorio con altura 0 (**sin fondo ni iconos**). Además, la comprobación del tamaño de `_NET_WM_STRUT` comparaba elementos con bytes y nunca aceptaba la reserva del panel.
5. **RPATH** también en las herramientas de efltk (`efluid`, `ecalc`, `etranslate`), que no encontraban `libefltk.so.2.0`.
6. **`etip/locale/de.po`**: cabecera `charset=CHARSET` (plantilla sin rellenar); `msgfmt` la rechaza cuando el `.po` es más nuevo que el `.mo` incluido (ocurre según las fechas que deja `git checkout`).

Avisos normales: `AC_TRY_LINK`… obsoletos al ejecutar `autoconf`; «Cannot find default scheme»; «xbattbar: Can't read proc info» (no hay `/proc/apm`).

### Programas de EDE 1.2
`edewm` (gestor de ventanas), `eworkpanel` (panel), `eiconman` (escritorio), `econtrol` (panel de control), `ecolorconf` (colores y letras), `edisplayconf` (pantalla), `ekeyconf` (atajos), `emenueditor` (editor del menú), `efinder` (búsqueda de archivos), `einstaller` (instalar paquetes), `esvrconf` (salvapantallas), `ewmconf` (gestor de ventanas), `eiconsconf` (iconos del escritorio), `epanelconf` (panel), `etimedate` (fecha y hora), `evolume` (mezclador), `elauncher`, `erun`, `etip`.

Además: `exset` (ajustes de X), y dentro de `eworkpanel` los cuadros «Acerca de» (`aboutdialog`) y cierre de sesión (`logoutdialog`), el selector de teclado (`keyboardchooser`), la batería, la CPU y la bandeja (`dock`). eFLTK 2.0.8 añade `efluid`, `ecalc` y `etranslate`. Comprobado el 2026-12-15 en `edeproject/svn` (etiquetas `ede-1.0.2`, `ede-1.1` y `ede-1.2`, y `trunk`): las tres versiones tienen los mismos programas (la 1.0.2 sin `ekeyconf`).

**Ojo con listas externas de «componentes de EDE 1.x»** (por ejemplo, la que Jose aportó el 2026-12-15): incluyen programas que **no existen** en ninguna versión 1.x. `eshutdown`, `eabout`, `eask`, `enotepad`, `epdfreader`/`epostscript`, `esccplus`, `epostoffice`, `eaddressbook`, `ecalendar`/`eworkbook`, `emplayer` y el paquete `ede-games` (`emines`, `etetris`…) no aparecen en el código. `ecdplayer` y `Casino` solo son entradas de menú (`datas/programs-links`) que lanzan programas externos, y de `ehelpbook` solo hay un icono. `edialog` y `eimage` son de la rama `ede-fltk2` (época de EDE 2.0), y `efiler` siempre fue un proyecto aparte. Tampoco es cierto que la 1.1/1.2 retirase utilidades: la lista es la misma desde la 1.0.2. Para EDE 1.x, la referencia es la lista de arriba.

### Qué se puede reutilizar
- **El código no se porta tal cual**: eFLTK deriva de FLTK 2 (otra jerarquía de clases, `layout()`, `Fl_String`, `Fl_Config`, `Fl_Main_Window` con vista/menú/estado), no de FLTK 1.4. Además, la integración (edewm, `Fl_WM`, propiedades EWMH) es X11.
- **Sirve como modelo de interfaz y de funciones** para reescribir con FLTK 1.4 y edelib. Utilidades que EDE 2.1 ya no tenía y que encajan con el catálogo (`02-catalogo-aplicaciones.md`): `emenueditor` → 19 (editor del menú), `efinder` → 22 (búsqueda de archivos), `edisplayconf` → 8 (pantallas), `evolume` → 7 (mezclador), `einstaller` → 20 (software); y `ekeyconf`, `esvrconf`, `ewmconf`, `eiconsconf`, `epanelconf` como referencia para los cuadros de `ede-conf`.
- ⬜ Revisar cada cuadro en la VM (capturas y notas) y anotar en el catálogo qué se toma de cada uno.

## EDE 2.1 (2009–2014) ✅
VM aparte (decisión de Jose: no mezclar): **`debian-ede21`**, igual que la de EDE 1, con SSH por `ssh -p 2224 jose@127.0.0.1` (reenvío NAT 127.0.0.1:2224 → 22). Si `ssh` da «kex_exchange_identification: Connection reset», la regla de reenvío está mal (puerto invitado distinto de 22).

Script: **`tools/legacy/build-ede21.sh [--deps]`**. Compila las ramas `master` de `ede-core` (edelib 2.1) y `ede`: el 2.1 original más los arreglos para GCC 13/C++23 y los de los bloques 1 y 2 (tests, desbordamientos, inyección en `ede-timedate`, `write`/`dup`/`chdir`, y 2.7/2.8 de pekwm). Ninguno cambia la interfaz; con el 2.7 pekwm carga las texturas como debía. Para el 2.1 exacto se compilaría desde `3576746` (`ede-core`) y `255d1d8` (`ede`); Jose prefirió `master`. Usa Jam (sin `-j`), FLTK 1.3 de Debian y pekwm; instala en `~/ede-legacy/ede21`.

Arreglos del script:
1. Los `configure` de edelib y de EDE solo aceptan FLTK 1.3.0–1.3.9 (patrón `"1.3."[0123456789]`); Debian 13 trae la **1.3.11**. Se parchea el patrón antes de ejecutarlos.
2. El manual HTML necesita asciidoc de Python 2 y falla; se compila todo lo demás y `jam -q install` falla igualmente si falta algún programa.
3. El instalador copia iconos a `~/Desktop`: se instala con un `HOME` temporal.

Sesión: `sudo apt install -y xorg xinit xterm dbus-x11` y `~/.xinitrc` con `exec dbus-launch --exit-with-session ~/ede-legacy/ede21/bin/startede` (evoke necesita bus de sesión); `startx` desde la consola. Probado en la VM el 2026-12-14 (Jose: «carga bien»).

## Pendiente
- ⬜ Revisar los cuadros de configuración y utilidades de EDE 1.2 y EDE 2.1 en las dos VM (capturas y notas) y anotar en el catálogo qué se toma de cada uno.
