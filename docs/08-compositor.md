# EDE Desktop 3.0 — Plan del compositor propio (`ede-compositor`)

Plan del punto **8.1** (2026-12-16), a partir del documento de arquitectura Wayland/wlroots de Jose y contrastado con el código de los repos. Los subpuntos se citan como 8.1.N.

**Estado:** plan escrito; **sustituir labwc sigue sin decidir**. Hasta que el compositor alcance la paridad (8.1.7), labwc es el compositor de EDE.

## 1. Objetivo y principios

- Compositor apilado (no mosaico) sobre wlroots, con solo lo que EDE usa. Comportamiento de referencia: Cinnamon.
- El compositor no lee la configuración de EDE: recibe parámetros por IPC y arranca con valores por defecto utilizables sin ningún cliente.
- **Primero un protocolo estándar; IPC propio solo para lo que no tenga protocolo.**
- Solo Wayland: sin XWayland. Las aplicaciones que solo funcionen en X11 no arrancarán.
- C++23, CMake, repo propio `ede-compositor` (directrices, sección 10), GPL-2+.

## 2. Plataforma

| Debian | wlroots | Para el compositor |
|---|---|---|
| 13 (trixie) | 0.18.2 | wlroots 0.20 pide wayland ≥ 1.24, libdrm ≥ 2.4.129, xkbcommon ≥ 1.8, wayland-protocols ≥ 1.47 y pixman ≥ 0.46: habría que llevar varias bibliotecas propias |
| sid / 14 | 0.20.x | objetivo |

- **Versión fijada: wlroots 0.20.** Trae `ext-workspace-v1`, que usa `ede-applet-pager`. La API cambia en cada versión menor.
- Desarrollo en la VM sid (clon de la de trabajo, ya acordado). Debian 13 sigue con labwc.
- Por comprobar: cómo conseguir wlroots 0.20 en el entorno de la nube y en la CI.

## 3. Correcciones al documento de partida

1. **Faltan protocolos que EDE ya usa** (ver sección 4): barra de tareas, escritorios, bloqueo, inactividad, capturas.
2. **Faltan los 4 escritorios virtuales y los atajos** de `ede-session/rc.xml`.
3. **Faltan las decoraciones de ventana.** `tinywl` no las tiene y Jose descartó las del cliente (CSD) por coherencia con el tema. Las dibuja el compositor (`xdg-decoration`). Es una de las piezas grandes.
4. **Los eventos `win.*` y `output.*` duplican `foreign-toplevel` y `wl_output`.** Se quitan, y con ellos casi todo `sync`.
5. **SQLite:** EDE ya guarda su configuración en ficheros `.conf` con edelib. Añadir SQLite crearía un segundo origen de verdad (decisión D1).
6. **C++ y cabeceras de wlroots:** varias no son C++ válido (`float color[static 4]`, un campo `namespace` en layer-shell; visto en 0.17, por comprobar en 0.20). Se aíslan en un puente en C17 en lugar de redefinir palabras clave.
7. **Listeners:** una clase RAII (`Listener`) que haga `wl_list_remove` en su destructor; desde 0.19 wlroots aborta si quedan listeners al destruir un objeto.
8. **`dwl` solo como lectura:** es GPL-3 y copiar su código impondría GPL-3. Se parte de `tinywl` (CC0).

## 4. Protocolos

| Protocolo | Quién lo necesita | Punto |
|---|---|---|
| xdg-shell | aplicaciones | 8.1.1 |
| wlr-layer-shell, xdg-output | panel, escritorio, notificaciones | 8.1.2 |
| xdg-decoration | ventanas FLTK y de terceros | 8.1.3 |
| wlr-foreign-toplevel-management | `ede-applet-taskbar`, `edelib::single_instance` | 8.1.4 |
| ext-workspace-v1 | `ede-applet-pager` | 8.1.4 |
| ext-session-lock | swaylock (`ede-screen-lock`) | 8.1.6 |
| ext-idle-notify, idle-inhibit | swayidle (`ede-idle`), reproductores | 8.1.6 |
| wlr-output-power-management | wlopm | 8.1.6 |
| wlr-output-management | wlr-randr, futuro `ede-display-conf` | 8.1.6 |
| screencopy o ext-image-copy-capture | grim | 8.1.6 |
| data-device, primary-selection, data-control | portapapeles, cliphist | 8.1.6 |
| xdg-activation, cursor-shape, viewporter, fractional-scale | aplicaciones | 8.1.6 |
| virtual-keyboard, virtual-pointer | pruebas (`vinput`) | 8.1.1 |

Más adelante: text-input e input-method, pointer-constraints y relative-pointer (juegos), gamma-control.

## 5. Reparto de responsabilidades

**Compositor:** salidas y hotplug; escena por capas (background, bottom, ventanas, top, pantalla completa, overlay, bloqueo); entrada, foco y atajos; escritorios; colocación y decoraciones; cambio de consola (Ctrl+Alt+Fn) y salida limpia.

**Fuera:** panel, escritorio y sus menús, lanzador, notificaciones, bloqueo, capturas, configuración.

Casos que el reparto tiene que resolver:

- **Super abre el menú de inicio con cualquier foco** (pendiente en `STATUS.md`): el compositor da el foco de teclado a la capa del panel y le entrega la tecla, así el menú tiene un *serial* válido para su grab. Por verificar con FLTK.
- **Menú de ventana** (clic derecho en la barra): el compositor emite `event winmenu <id> <x> <y>` y un cliente de EDE lo dibuja en la capa overlay. Necesita un proceso que escuche (el panel). En la primera versión basta con los botones y los atajos.
- **Diálogos de tamaño fijo** (mínimo = máximo): sin botón de maximizar, sin maximización y centrados sobre su ventana padre.
- **Bloqueo:** si el programa de bloqueo muere, la pantalla sigue tapada.
- **Texto de la barra de título:** pango y cairo en el compositor (decisión D2). Los botones se dibujan por código; los de `ede-themes` (imágenes) quedan para más adelante.

## 6. IPC

Socket `$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock` (así convive una instancia anidada), permisos `0600`, comprobación del usuario con `SO_PEERCRED`, en el `wl_event_loop`, líneas de hasta 1024 bytes. Si una línea se pasa, se descarta entera hasta el siguiente `\n`.

| Orden | Efecto |
|---|---|
| `set <clave> <valor>` | parámetro (borde, colores y letra del título, foco, repetición, distribución de teclado, escritorios) |
| `bind <teclas> <acción>` / `unbind <teclas>` | acción interna (`workspace 2`, `close`…), `exec <programa> <args>` sin shell, o `send panel` |
| `win <id> <acción>` | solo para el menú de ventana |
| `reload-begin` / `reload-end` | reemplaza de una vez todos los atajos |
| `exit` | terminar la sesión |

Respuesta a cada orden: `ok` o `error <motivo>`. Eventos: `winmenu`.

El documento pide no dejar demonios residentes: un aplicador (`ede-settings-apply`) lee los `.conf`, envía las órdenes y termina. Los atajos `exec` los lanza el compositor, así siguen funcionando aunque caiga el panel.

## 7. Fases

Cada fase termina cuando se cumple su criterio, en la VM sid y sin errores de ASan/UBSan.

| Punto | Contenido | Criterio de terminado |
|---|---|---|
| **8.1.0** | Repo, VM sid, wlroots 0.20, puente C17, CMake y CI | compila un binario C++23 que abre backend, renderer y escena |
| **8.1.1** | `tinywl` reescrito: ventanas, foco, mover, redimensionar, VT, salida; modos anidado y headless | `foot` y `ede-calc` se usan en sesión real y anidada |
| **8.1.2** | Varias salidas, hotplug, escala, layer-shell con zonas exclusivas, popups y foco on-demand | panel, escritorio y notificaciones igual que en labwc; 100 ciclos de apagar y encender salidas sin fallos |
| **8.1.3** | Decoraciones, maximizar, minimizar, pantalla completa, cascade, ajuste a bordes, siempre encima, diálogos fijos | las ventanas de EDE y Firefox se manejan solo con el ratón |
| **8.1.4** | Escritorios, foreign-toplevel, ext-workspace, Super+Tab | barra de tareas, paginador e instancia única funcionan sin cambiarlos |
| **8.1.5** | IPC, atajos, aplicador, `startede` en `ede-session`, `edelib::CompositorSession` en lugar de `LabwcSession` | teclado y salir de la sesión funcionan; cambiar de compositor no toca las aplicaciones |
| **8.1.6** | Protocolos de sesión diaria (sección 4) | bloqueo, inactividad, capturas, portapapeles y cambio de resolución funcionan |
| **8.1.7** | Paridad y relevo | pasa `03-orden-pruebas.md`, Jose lo usa a diario y decide hacerlo el predeterminado; `.deb` |

`ede-keyboard-conf` y `ede-shutdown` dependen hoy de labwc (`LabwcSession.h`, `LABWC_PID`): se adaptan en 8.1.5.

## 8. Lo que se pierde o cambia al dejar labwc

- **labwc-tweaks** deja de valer (`07-configuracion-labwc.md`): ratón y panel táctil, cursor, tema de ventanas y atajos necesitarían cuadros propios en EDE.
- El tema `themerc` de EDE se traduce a órdenes `set`.
- Menú raíz: ya lo cubre `ede-desktop`.
- Enrollar ventana (shade) y ventana en todos los escritorios: por decidir si entran.
- El PR de tamaño fijo anunciado en labwc#1294 sigue sirviendo mientras labwc sea el compositor.
- El mantenimiento de seguir cada versión de wlroots pasa a EDE.

## 9. Decisiones pendientes de Jose

| | Cuestión | Propuesta |
|---|---|---|
| D0 | ¿Se sustituye labwc? | empezar 8.1.0–8.1.2 y decidir entonces, con el código delante |
| D1 | Configuración en SQLite o en los `.conf` actuales | los `.conf` actuales |
| D2 | pango y cairo dentro del compositor para los títulos | sí |
| D3 | Compositor propio también en Debian 13 | no: Debian 13 sigue con labwc |
