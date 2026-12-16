# EDE Desktop 3.0 — Plan del compositor propio (`ede-compositor`)

Punto **8.1** del plan. Los subpuntos se citan como 8.1.N. Escrito y revisado punto a punto con Jose el 2026-12-16.

**Estado:** falta revisar con Jose las fases (sección 8) y decidir D0 (sustituir labwc). Sin código todavía.

## 1. Principios

- Compositor apilado (no mosaico) sobre wlroots. Referencia de comportamiento: Cinnamon.
- No inflar: un protocolo o función entra solo cuando algo que se usa lo necesita.
- **Solo Wayland puro: sin XWayland.** Lo que solo funcione en X11 no arranca.
- **Cero duplicidades:** primero el protocolo estándar; IPC propio solo para lo demás.
- El compositor no lee la base de datos ni ficheros de configuración de EDE.
- Reimplementación por pasos: las partes de EDE se adaptan cuando llega su turno.
- C++23, CMake, repo propio `ede-compositor`, GPL-2+.

## 2. Norma para todo EDE: nada configurable en el código

- Valores (colores, tamaños, tiempos, rutas, programas), todas las teclas y combinaciones (también del ratón) y los textos se configuran fuera del código.
- En el código solo quedan **salvaguardas**, que actúan si no llega la configuración: cambiar de consola, salir de la sesión, teclado básico, colores legibles y los textos en inglés marcados con `_()`.

## 3. Configuración y textos: SQLite

| Base de datos | Contiene | Quién la escribe |
|---|---|---|
| Del paquete, solo lectura (`PREFIX/share/ede/`) | valores por defecto y traducciones | la instalación |
| Del usuario (`~/.config/ede/ede.db`) | solo lo que el usuario cambia | el usuario, a través de EDE |

- Se consultan juntas con `ATTACH DATABASE`. No hay claves foráneas entre bases de datos: las referencias se comprueban al generar el paquete.
- **Solo `ede-core` habla con SQLite**; los programas usan edelib. `ede-core` es lo primero que se migra.
- **Sin `.conf`**, sin importarlos ni convivir con ellos: un programa no se arranca hasta que está migrado.
- Textos: `_()` con el inglés en el código, `xgettext` y `.po` como material de origen; al generar el paquete se cargan en la base de datos. En ejecución no se usan `.mo`. Cada programa carga solo sus textos y su idioma (hoy unos 300 textos distintos).
- Plurales: EDE no usa ninguno hoy. La tabla reserva el número de forma; el evaluador de `Plural-Forms` se escribe cuando haga falta.
- Pendiente: `ede-calc` usa solo FLTK, sin edelib; para cumplir la norma tendría que usar `ede-core` o quedar como excepción.
- Fallo visto en el código, sin reproducir: `edelib::Config::save()` crea el temporal en el directorio de trabajo y no junto al destino.

## 4. Plataforma y forma de trabajo

- **wlroots 0.20 propia**, versión fijada (¿repo `ede-wlroots`, como `ede-fltk`?). Se sube cuando convenga, sin quedarse más de una versión atrás.
- Desarrollo en una VM con **sid**, por SSH desde la aplicación de escritorio de Claude.
- Al acabar 8.1.2, prueba de compilación en Debian 13 (y después en Mint 27) con la wlroots propia enlazada dentro. Si se complica, Debian 13 sigue con labwc. En Debian 13 `wayland`, `wayland-protocols` y `xkbcommon` suficientes están en backports; `libdrm` (≥ 2.4.129, trae 2.4.124) y `pixman` (≥ 0.46, trae 0.44) habría que compilarlas; sin probar. Las bibliotecas privadas, solo por RPATH (no `LD_LIBRARY_PATH`).
- **El trabajo nuevo va en una rama `next`** de cada repo; `main` queda como está hasta completar la reimplementación, y sus arreglos se pasan a `next`.

## 5. Compositor

**Dentro:** salidas y hotplug; escena por capas; entrada, foco y atajos; 4 escritorios; colocación, ajuste a bordes y decoraciones; cambio de consola y salida limpia.

**Fuera:** panel, escritorio y menús, lanzador, notificaciones, bloqueo, configuración.

- **Arranque:** el compositor arranca lo mínimo (pantalla, bucle Wayland, IPC; pantalla en negro y sin entrada), lanza el aplicador, recibe la configuración y `ready`, activa la entrada y se lanza el escritorio. Sin `ready` en unos segundos, sigue con las salvaguardas.
- **Ventanas:** 4 escritorios y mover entre ellos, Super+Tab, maximizar, minimizar, cerrar, pantalla completa, ajuste a bordes, siempre encima o debajo. **Fuera:** enrollar y ventana en todos los escritorios.
- **Decoraciones** en el compositor (`xdg-decoration`): título, minimizar, maximizar, cerrar y bordes; colores del tema EDE actual; botones dibujados por código. Diálogos de tamaño fijo sin maximizar. Algunas aplicaciones dibujan siempre su propia barra.
- **Texto del título:** fcft y pixman (sin pango ni cairo), en un módulo aparte para poder cambiarlo. Limitación: texto de derecha a izquierda.
- **Menú de ventana:** aplazado.
- **Super** abre el menú de inicio con cualquier foco: el compositor da el teclado al panel y le entrega la tecla (por comprobar con FLTK).
- Si el programa de bloqueo muere, la pantalla sigue tapada.

Notas técnicas: aislar en C17 las cabeceras de wlroots que no son C++ válido (visto en 0.17); listeners con una clase RAII; partir de `tinywl` (CC0) y usar `dwl` (GPL-3) solo como lectura.

## 6. IPC

Socket `$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`, permisos `0600`, `SO_PEERCRED`, en el `wl_event_loop`, líneas de hasta 1024 bytes (las más largas se descartan enteras).

Órdenes: `set <clave> <valor>`, `bind`/`unbind` (acción interna, `exec` sin shell o enviar al panel), `ready`, `exit`. Respuesta `ok` o `error <motivo>`. **Sin eventos de ventanas ni de monitores**: ya los dan `foreign-toplevel`, `ext-workspace` y `wl_output`.

El aplicador lee la base de datos, envía las órdenes y termina.

## 7. Protocolos

| Protocolo | Para qué | Punto |
|---|---|---|
| xdg-shell | aplicaciones | 8.1.1 |
| virtual-keyboard, virtual-pointer, screencopy | pruebas (`vinput`, `grim`) | 8.1.1 |
| wlr-layer-shell, xdg-output | panel, escritorio, notificaciones | 8.1.2 |
| xdg-decoration | decoraciones | 8.1.3 |
| foreign-toplevel, ext-workspace-v1 | barra de tareas, paginador, instancia única | 8.1.4 |
| ext-session-lock, ext-idle-notify, idle-inhibit, output-power | bloqueo e inactividad | 8.1.6 |
| data-device, primary-selection, viewporter, fractional-scale, cursor-shape, xdg-activation | Firefox y demás | 8.1.6 |

Esperan a que algo los use: data-control (historial del portapapeles), output-management (`ede-display-conf`; hasta entonces, resolución preferida), métodos de entrada, captura del puntero (juegos), gamma-control.

## 8. Fases (por revisar)

Cada fase termina cuando cumple su criterio, en la VM sid y sin errores de ASan/UBSan.

| Punto | Contenido | Criterio de terminado |
|---|---|---|
| **8.1.0** | Repo, VM sid, wlroots 0.20, puente C17, CMake y CI | un binario C++23 abre backend, renderer y escena |
| **8.1.1** | `tinywl` reescrito: ventanas, foco, mover, redimensionar, VT, salida; anidado y headless | `foot` se usa en sesión real y anidada |
| **8.1.2** | Varias salidas, hotplug, escala, layer-shell, popups, foco on-demand | un cliente de capa funciona; 100 ciclos de salidas sin fallos |
| **8.1.3** | Decoraciones y gestión de ventanas | las ventanas se manejan solo con el ratón |
| **8.1.4** | Escritorios, foreign-toplevel, ext-workspace, Super+Tab | barra de tareas y paginador funcionan |
| **8.1.5** | IPC, arranque con `ready`, aplicador, `ede-session` | atajos, teclado y salida desde la configuración |
| **8.1.6** | Protocolos de sesión diaria | bloqueo, inactividad, copiar y pegar y escala funcionan |
| **8.1.7** | Paridad y relevo | Jose lo usa a diario; `.deb` |

Por encajar en las fases: la capa SQLite de `ede-core` y la migración de cada programa (panel y escritorio se necesitan migrados desde 8.1.2).

## 9. Lo que cambia al dejar labwc

- labwc-tweaks deja de valer: ratón y panel táctil, cursor, tema y atajos necesitan cuadros propios.
- El mantenimiento de seguir cada versión de wlroots pasa a EDE.
- El PR de labwc#1294 solo sirve mientras labwc sea el compositor.

## 10. Decisiones

| | Cuestión | Estado |
|---|---|---|
| D0 | ¿Se sustituye labwc? | pendiente |
| D1 | Configuración | SQLite (sección 3) |
| D2 | Texto de los títulos | fcft y pixman |
| D3 | ¿Compositor propio en Debian 13? | según la prueba tras 8.1.2 |
