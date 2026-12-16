# EDE Desktop 3.0 — Plan del compositor propio (`ede-compositor`)

Punto **8.1** del plan. Los subpuntos se citan como 8.1.N. Escrito y revisado punto a punto con Jose el 2026-12-16.

**Estado:** plan revisado y D0–D3 decididas. 8.1.0 y 8.1.1 hechas y fusionadas; 8.1.2 en la rama `claude/8.1.2` (y 8.1.3 apilada en `claude/8.1.3`) (`ede-core`, `ede-compositor`, `ede`): capa SQLite, IPC, arranque con `ready` y aplicador hechos y probados en headless y en la pantalla real de la VM `ede-sid` (2026-12-16, por Jose: disposición `es` desde la base de datos, atajo `Super+Return` de la base y salida).

## 1. Principios

- Compositor apilado (no mosaico) sobre wlroots. Referencia de comportamiento: Cinnamon.
- No inflar: un protocolo o función entra solo cuando algo que se usa lo necesita.
- **Solo Wayland puro: sin XWayland.** Lo que solo funcione en X11 no arranca.
- **Cero duplicidades:** primero el protocolo estándar; IPC propio solo para lo demás.
- El compositor no lee la base de datos ni ficheros de configuración de EDE.
- Reimplementación por pasos: las partes de EDE se adaptan cuando llega su turno.
- **C23**, CMake, repo propio `ede-compositor`, GPL-2+ (Jose, 2026-12-16). El resto de EDE sigue en C++ porque FLTK es C++.
- Seguridad al máximo (sección 5.1).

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

- **wlroots 0.20, la de la distribución.** Solo se trabaja en distribuciones que la traigan; no se compila una copia propia. Debian 13 queda fuera del plan.
- Desarrollo en una VM con **sid**, por SSH desde la aplicación de escritorio de Claude.
- Las bibliotecas privadas de EDE (la FLTK parcheada), solo por RPATH (no `LD_LIBRARY_PATH`).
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

Notas técnicas: en C no hace falta puente para las cabeceras de wlroots; cada `wl_listener` se da de baja explícitamente en la función que destruye su objeto; partir de `tinywl` (CC0) y usar `dwl` (GPL-3) solo como lectura.

### 5.1 Seguridad (valen también para el C++ del resto de EDE; se comprueban en 8.1.0 con GCC y wlroots 0.20)

- Avisos: `-Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Wstrict-prototypes`; `-Werror` en CI.
- Análisis: `gcc -fanalyzer` y `clang-tidy` en CI.
- Endurecimiento: `_FORTIFY_SOURCE=3`, `-fstack-protector-strong`, `-fstack-clash-protection`, `-fcf-protection` (amd64, enlazando además con `-z ibt -z shstk`: los ficheros de arranque de glibc en Debian no llevan la propiedad CET), `-ftrivial-auto-var-init=zero`, PIE y RELRO completo. Las dependencias se incluyen como cabeceras de sistema (`-isystem`) para que avisos y clang-tidy solo miren nuestro código.
- Pruebas: ASan y UBSan en todas las fases; fuzzing del analizador de órdenes del IPC.
- Código: toda reserva y toda llamada del sistema se comprueban; cadenas siempre con longitud; lo que llega por el socket es no fiable.

## 6. IPC

Socket `$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`, permisos `0600`, `SO_PEERCRED`, en el `wl_event_loop`, líneas de hasta 1024 bytes (las más largas se descartan enteras).

Órdenes: `set <clave> <valor>`, `bind`/`unbind` (acción interna, `exec` sin shell o enviar al panel), `ready`, `exit`. Respuesta `ok` o `error <motivo>`. **Sin eventos de ventanas ni de monitores**: ya los dan `foreign-toplevel`, `ext-workspace` y `wl_output`.

El aplicador lee la base de datos, envía las órdenes y termina.

## 7. Protocolos

| Protocolo | Para qué | Punto |
|---|---|---|
| xdg-shell | aplicaciones | 8.1.1 |
| virtual-keyboard, virtual-pointer, screencopy | pruebas (`vinput`, `grim`) | 8.1.1 |
| wlr-layer-shell, xdg-output | panel, escritorio, notificaciones | 8.1.3 |
| xdg-decoration | decoraciones | 8.1.4 |
| foreign-toplevel, ext-workspace-v1 | barra de tareas, paginador, instancia única | 8.1.5 |
| ext-session-lock, ext-idle-notify, idle-inhibit, output-power | bloqueo e inactividad | 8.1.6 |
| data-device, primary-selection, viewporter, fractional-scale, cursor-shape, xdg-activation | Firefox y demás | 8.1.6 |

Esperan a que algo los use: data-control (historial del portapapeles), output-management (`ede-display-conf`; hasta entonces, resolución preferida), métodos de entrada, captura del puntero (juegos), gamma-control.

## 8. Fases

Cada fase termina cuando cumple su criterio, en la VM sid y sin errores de ASan/UBSan. Orden aprobado por Jose el 2026-12-16.

| Punto | Contenido | Criterio de terminado |
|---|---|---|
| **8.1.0** | Repo, VM sid, wlroots 0.20, CMake, medidas de seguridad y CI | un binario C23 abre backend, renderer y escena |
| **8.1.1** | `tinywl` reescrito: ventanas, foco, mover, redimensionar, VT, salida; anidado y headless; solo salvaguardas | `foot` se usa en sesión real y anidada |
| **8.1.2** | Capa SQLite en `ede-core`, IPC, arranque con `ready`, aplicador | atajos y teclado salen de la base de datos |
| **8.1.3** | Varias salidas, hotplug, escala, layer-shell, popups; migrar panel y escritorio | el escritorio EDE funciona sobre el compositor; 100 ciclos de salidas sin fallos |
| **8.1.4** | Decoraciones y gestión de ventanas | las ventanas se manejan solo con el ratón |
| **8.1.5** | Escritorios, foreign-toplevel, ext-workspace, Super+Tab | barra de tareas y paginador funcionan |
| **8.1.6** | Protocolos de sesión diaria | bloqueo, inactividad, copiar y pegar y escala funcionan |
| **8.1.7** | Paridad y relevo (`ede-session`, `edelib::CompositorSession`) | Jose lo usa a diario; `.deb` |

El resto de programas se migran a SQLite según se vayan necesitando.

## 9. Lo que cambia al dejar labwc

- labwc-tweaks deja de valer: ratón y panel táctil, cursor, tema y atajos necesitan cuadros propios.
- El mantenimiento de seguir cada versión de wlroots pasa a EDE.
- El PR de labwc#1294 solo sirve mientras labwc sea el compositor.

## 10. Decisiones

| | Cuestión | Estado |
|---|---|---|
| D0 | ¿Se sustituye labwc? | sí (2026-12-16); labwc sigue en `main` hasta 8.1.7 |
| D1 | Configuración | SQLite (sección 3) |
| D2 | Texto de los títulos | fcft y pixman |
| D3 | ¿Compositor propio en Debian 13? | no: fuera del plan |

## 11. Decisiones técnicas de 8.1.1 (2026-12-16)

Tomadas por Claude sin contradecir este plan (norma de Jose: lo técnico lo decide Claude y se anota aquí). Detalle del código en el `CLAUDE.md` de `ede-compositor`.

- **Código:** `main.c`, `output.c`, `view.c`, `input.c` y `server.h`. Base: `tinywl` (CC0). **dwl (GPL-3) solo se lee** para el comportamiento, sin copiar código; de ahí: la liberación de una tecla que consumió el compositor no llega al cliente, los atajos del compositor no se repiten (una tecla de cambio de consola mantenida devolvía la pantalla) y el foco pasa a otra ventana al cerrarse la que lo tenía.
- **Salvaguardas fijas** (hasta que 8.1.2 traiga la configuración): Ctrl+Alt+F1–F12 cambian de consola, Ctrl+Alt+Retroceso sale, Alt+arrastrar con el botón izquierdo mueve y con el derecho redimensiona (no hay otra forma de manejar ventanas hasta las decoraciones de 8.1.4); teclado básico, repetición 25/600, cursor de 24 px y modo preferido de cada salida.
- **Línea de órdenes** (no cuenta como configurable: es de quien lo lanza): `--init-only`, `--debug`, `--timeout S`, `--test-protocols` y `-- PROGRAMA [ARGS]` (`execvp`, sin shell).
- **Protocolos de prueba solo con `--test-protocols`:** virtual-keyboard, virtual-pointer y screencopy (como en la sección 7) y **xdg-output, adelantado desde 8.1.3** porque `grim` sin él ve una pantalla de 0×0. Sin la opción, ningún cliente puede inyectar entrada ni capturar la pantalla.
- **Mover y redimensionar a petición del cliente:** exige el serial del clic que recibió y que tenga el puntero; no se comprueba la superficie de origen porque la barra de título dibujada por el cliente es una subsuperficie.
- **Popups** sin padre xdg: rechazados (las capas llegan en 8.1.3).
- **clang-tidy:** se desactiva `bugprone-signed-bitwise` (las banderas de wlroots son enums con signo) y, antes, `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` (marca todo `fprintf`). Las medidas de 5.1 siguen todas activas.
- **Pruebas:** `ctest` con `init-only` y `headless-foot` (foot real, captura con `grim`, salida limpia), también con ASan/UBSan, y la CI las ejecuta. Probar la entrada con `vinput` (sin modificadores) mueve una ventana arrastrando su barra de título; los atajos con Ctrl/Alt solo se pueden probar a mano en la VM.
- **VM:** tema de cursores `adwaita-icon-theme` instalado; sin él no se ve el cursor.
- **Pantalla real (2026-12-16):** con `WLR_RENDERER=pixman` el compositor arranca sobre DRM en la VM `ede-sid` (`vmwgfx`) y abre una ventana de foot sin errores. La VM no tiene 3D: sin esa variable falla al instante (ni GLES2 ni Vulkan) y el error solo sale en el registro. Falta comprobar a mano el cursor, escribir, Alt+arrastrar y salir con el teclado. Lanzarlo por SSH necesita una consola libre (tty8; en tty2 hay un getty y falla con `VirtualTerminalAlreadyTaken`); el comando está en el `CLAUDE.md` de `ede-compositor`.
- **Atajos y el portátil:** Ctrl+Alt+Fn y Ctrl+Alt+Retroceso chocan con las teclas del sistema del portátil de Jose (se estropeó su sesión gráfica mientras se probaba, causa sin confirmar). En la VM se envían desde el menú de VirtualBox (*Input → Keyboard → Insert…*). **Pendiente para 8.1.2:** elegir salvaguardas que no choquen con el anfitrión.
- **3D en la VM:** se pospone; el renderer GLES2 se probará en hardware real antes de 8.1.7.
- **Cambio de consola (2026-12-16):** `logind` lo negaba (`Permission denied`) porque la VM no tenía `polkitd`; ya instalado, falta repetir la prueba. **El paquete de EDE debe depender de `polkitd`.** Alt+arrastrar tampoco se puede probar en este anfitrión (el portátil se queda esa combinación); arrastrar la barra de título de foot sí mueve la ventana. En 8.1.2 las salvaguardas se eligen contando con ese choque.

## 12. Decisiones técnicas de 8.1.2 (2026-12-16)

Jose dejó a Claude elegir las salvaguardas y fijó el alcance de `ede-core` (nada de `Config`; solo SQLite). El resto lo decide Claude.

- **Salvaguardas nuevas** (sustituyen a las de 8.1.1, que chocaban con el portátil): `Ctrl+Alt+Shift+F1..F12` cambian de consola, `Ctrl+Alt+Shift+Retroceso` sale, `Super` + botón izquierdo mueve y `Super` + botón derecho redimensiona. Siguen fijas en el código y activas aunque la base de datos defina otras.
- **`ede-core` solo con SQLite:** la capa nueva (`edelib/Db.h`) no importa ni lee `.conf` ni usa `edelib::Config`. `Config` no se toca en 8.1.2 porque quitarla rompe a todos los programas; se retira cuando el último esté migrado, y entonces no queda rastro. Hasta entonces `main` sigue como está.
- **Base inicial:** el origen son ficheros SQL de texto en `ede-core/data/` (esquema y valores por defecto, con `PRAGMA user_version`); al compilar/empaquetar `sqlite3` genera la base del paquete, de solo lectura. La del usuario se crea vacía con el mismo esquema al primer cambio; las consultas ven ambas con `ATTACH` (la del usuario manda).
- **Esquema mínimo:** `settings(key, value)` y `bindings(combo, action, arg)`; claves de teclado `keyboard.layout`, `keyboard.variant`, `keyboard.options`, `keyboard.repeat_rate` y `keyboard.repeat_delay`. Las tablas de textos llegan cuando un programa las necesite.
- **Aplicador:** `ede-compositor-apply`, en `ede-core` (es quien habla con SQLite), lee la base, envía `set`/`bind`/`ready` por el socket del IPC (sección 6) y termina. El compositor lo lanza con `--applier RUTA`; `--ready-timeout S` fija la espera (salvaguarda: 5 s).
- **IPC:** el analizador de líneas es un módulo aparte (`ipc_parse.c`, sin dependencias de wlroots) para poder pasarle un fuzzer de libFuzzer y las pruebas de ASan/UBSan.
- **CI de `ede-core`:** necesita `libsqlite3-dev` (Debian 13 trae 3.46; basta).
- **Ramas:** `ede-core` no tiene `next`; `claude/8.1.2` sale de `main` en `ede-core`, `ede` y `ede-compositor`, y se pasará a `next` cuando Jose decida crearla.
- **Hecho en 8.1.2 (2026-12-16):** `edelib::Db` y `ede-db-build` (`ede-core` 3.2.0); `ede-compositor-apply` (`ede-core`); IPC con analizador aparte y prueba de fuzzing (semilla fija en `ctest`; el objetivo de libFuzzer, `-DEDE_FUZZ=ON`, no se ha podido probar: la VM `ede-sid` no trae el runtime de libFuzzer); órdenes `set` (teclado: disposición, variante, opciones, repetición), `bind`/`unbind` (teclas y botones; acciones `switch-vt`, `exit`, `exec`, `move-window`, `resize-window`) y `ready`; el compositor arranca sin entrada hasta `ready` o hasta `--ready-timeout` (5 s). Las pruebas de `ctest` pasan en Release, con ASan/UBSan, con `gcc -fanalyzer -Werror` y con clang-tidy (que ahora revisa todos los `.c` en la CI).
- **Una `set` de teclado que no compila** deja el mapa anterior y se queda con el valor: disposición y variante llegan una a una, así que el aplicador tolera el error de la primera de un par que solo vale junto.
- **Pendiente de 8.1.2:** que `Db` valide referencias entre la base del paquete y la del usuario al generar el paquete (sección 3); ejecutar `run_tests` de `ede-core` completo (la VM `ede-sid` no tiene la FLTK parcheada).

## 13. Decisiones técnicas de 8.1.3 (2026-12-16)

Jose dejó el orden y el alcance a Claude («escoge la solución más adecuada»). Orden: primero el compositor, probado en headless; después migrar `ede-panel`, `ede-desktop` y `ede-desktop-conf` a `Db`; al final, el escritorio entero sobre el compositor. Ramas `claude/8.1.3` apiladas sobre `claude/8.1.2` (que sigue sin fusionar).

- **Salidas:** cualquier número, con altas y bajas en caliente; una salida nueva se coloca a la derecha de las que hay y con su modo preferido. Hasta que exista `output-management` (sección 7) no hay más configuración de posición ni de modo.
- **Escala:** entera (1–4) por salida, `set output.NOMBRE.scale N`; se guarda aunque la salida no exista aún (hotplug) y se aplica cuando aparece. La fraccionaria llega en 8.1.6. El aplicador envía ahora las claves `keyboard.*` y `output.*`. Las claves de la IPC admiten mayúsculas por el nombre de la salida (`output.eDP-1.scale`).
- **wlr-layer-shell** (versión 4): orden de apilado fondo, abajo, ventanas, arriba, popups de capas, encima. wlroots no trae la cabecera del protocolo: el XML (wlr-protocols, MIT) está en `protocols/` y CMake genera la cabecera con `wayland-scanner` (la CI necesita `libwayland-bin` y `wayland-protocols`). Zonas exclusivas, anclas y márgenes con el ayudante de la escena de wlroots. Una superficie sin salida va a la salida del cursor; si su salida se desenchufa, se cierra (`closed`) y el cliente decide.
- **Teclado de las capas:** una superficie `exclusive` en las capas de arriba o encima toma el teclado hasta que se desmapea; una `on_demand` lo recibe al hacer clic; mientras una exclusiva lo tenga, hacer clic en una ventana no se lo quita. Sin probar en automático (el backend headless no tiene teclado): se comprueba en la VM.
- **Popups de capas** (los menús del panel y del fondo): viven en un árbol por encima de las ventanas, para que un menú abierto desde el escritorio no quede tapado; se limitan a la salida de su capa.
- **Ventanas:** una ventana nueva se abre en lo que los paneles dejan libre de la salida donde está el cursor (la colocación de verdad es de 8.1.4). Las de una salida que desaparece pasan a la primera.
- **xdg-output** siempre activo (lo piden el panel y `grim`); screencopy sigue solo con `--test-protocols`.
- **Pruebas en headless:** órdenes de IPC `output-add` y `output-remove NOMBRE`, solo con `--test-protocols` y el backend headless. La prueba `layers` pone dos salidas con un panel de zona exclusiva y un popup en cada una, mira los píxeles con `grim`, comprueba la colocación de una ventana y un cambio de escala, hace **100 ciclos** de una salida que aparece y desaparece con el panel funcionando y 20 bajas con el popup abierto; en Release y con ASan/UBSan.
- **Fallo encontrado:** un commit que solo traía un búfer hacía que el compositor reconfigurase la superficie, y el cliente respondía con otro commit, sin fin (unas mil configuraciones por segundo). Ahora solo se reorganiza en el primer commit y en los que cambian el estado.
- **Carrera inevitable del protocolo:** un cliente que pide un popup a una capa que el compositor ya cerró se queda con un popup sin padre y wlroots lo desconecta; no es de EDE. El cliente de prueba solo abre popups en salidas que no se van a quitar, o quita la salida después de verlo.
- **Comprobado el 2026-12-16 (VM `ede-sid`, compositor headless con `--test-protocols` y `vinput` como ratón y teclado virtuales; wlroots admite el teclado virtual, así que el teclado de las capas sí se prueba en automático):**
  - Escritorio completo: `ede-desktop` con fondo y icono, `ede-panel` con todos sus applets (el de barra de tareas avisa de que falta `wlr-foreign-toplevel-management`: es de 8.1.5).
  - Menú del escritorio (clic derecho), menú de inicio y emergente del volumen: se abren en su sitio y **se cierran con clic fuera**.
  - Teclado: un clic en el campo del panel (capa `on_demand`) y lo escrito llega. Tras hacer clic en el fondo (capa sin teclado) el panel **conserva** el teclado; es lo que decidimos para `on_demand`, a revisar con 8.1.5.
  - Arrastrar un icono guarda `icons.pos.NOMBRE.x/.y` en la base del usuario; Aceptar en `ede-desktop-conf` guarda `desktop.*` e `icons.*` y el escritorio reacciona al momento.
  - El menú de inicio sale vacío si el entorno no trae `XDG_CONFIG_DIRS` (con el prefijo) y `XDG_MENU_PREFIX=ede-`; lo pone la sesión (`ede-session`), no el compositor.
  - `edelib-db` pasa con los nuevos valores por defecto.
- **Pendiente tras 8.1.3 (no la bloquea):** probar en la pantalla real el cambio de VT con el escritorio; migrar a `Db` los applets y `ede-session` y el resto de programas que aún usan `.conf` (según se vayan necesitando, sección 8); Aceptar guarda todas las claves, no solo las cambiadas.

## 14. Decisiones técnicas de 8.1.4 (2026-12-16)

Jose pidió completar la sección y probarla al final. Rama `claude/8.1.4` en `ede-compositor`, `ede-core` y `ede`, sobre `main` (que ya trae 8.1.2 y 8.1.3).

- **Decoraciones del lado del servidor** con `xdg-decoration`: el compositor contesta siempre «server side». Quien no use el protocolo dibuja su propio marco y no recibe ninguno. Se dibujan en `decor.c`: la barra de título es **un solo búfer ARGB** hecho con pixman y fcft (título con corte por anchura, botones minimizar, maximizar y cerrar a la derecha); los tres lados restantes son rectángulos de la escena. Nada de la geometría se guarda aparte: el dibujo y la detección de clics salen de las mismas cuentas.
- **Configuración** (`set` por la IPC, valores por defecto en `ede-core/data/defaults.sql`, el aplicador los envía): `decoration.title_height` (16–64), `decoration.border_width` (1–16), `decoration.font` (nombre de fcft), `decoration.active_bg/active_fg/inactive_bg/inactive_fg` (`#rrggbb`), `window.placement` (`cascade` o `center`), `window.double_click_ms` (100–2000). En el código solo quedan salvaguardas con los mismos valores.
- **Acciones de teclado** nuevas: `close-window`, `maximize-window` (alterna), `minimize-window`, `restore-window`. Atajos por defecto: Alt+F4, Alt+F10, Alt+F9, Alt+Mayús+F9.
- **Ratón:** botones (el clic cuenta si se suelta sobre el mismo botón), arrastrar la barra mueve, doble clic maximiza y restaura, los bordes (y esquinas, más largas que el borde) redimensionan con el cursor de cada borde, y todo respeta el tamaño mínimo y máximo del cliente. Un clic en el marco nunca llega al cliente. Super+botón izquierdo/derecho sigue siendo salvaguarda para ventanas sin marco.
- **Ventanas especiales:** una ventana de tamaño fijo (mínimo = máximo) no tiene botón de maximizar ni bordes; un diálogo (con padre) solo tiene el botón de cerrar y se abre centrado en su padre. Esto resuelve lo que se había comprobado en labwc#1294 (`size_range` no impedía maximizar): aquí el compositor decide.
- **Maximizar y pantalla completa:** maximizada ocupa lo que dejan libre los paneles (sin bordes laterales, con la barra de título); sigue a los paneles si cambian. Pantalla completa cubre la salida entera, **por encima de la capa top** (árbol propio entre top y los popups de capas), sin marco. Una ventana que pide empezar maximizada o a pantalla completa lo consigue al mostrarse. Al volver se recupera el tamaño y la posición guardados.
- **Minimizar:** oculta el nodo y pasa el teclado a la siguiente. Sin barra de tareas (8.1.5) solo se recupera con `restore-window`; `ede-panel` lo hará con foreign-toplevel.
- **Colocación:** cascada desde la esquina del área libre (paso = altura de la barra; vuelve al principio cuando no cabe) o centrada; si la ventana no cabe se le pide el tamaño del área libre.
- **Corrección de paso:** el origen del árbol de una ventana xdg es la esquina de su geometría (no de su superficie); el código de tinywl sumaba `geometry.x` de más. Ahora todo sale de `view_client_box`.
- **El teclado ya no decide quién está activa:** la ventana activa se guarda aparte, para que el marco cambie de color también sin teclado.
- **Pruebas:** `tests/windows.sh` (con `vinput`; se salta sin él) pasa en Release y con ASan/UBSan; `layers` cambia solo porque foot ahora lleva marco (su ventana se abre en 4,54). `clang-tidy` y `-fanalyzer` sin avisos. CI: añadidos `libfcft-dev` y `libpixman-1-dev`.
- **Sin hacer (a propósito):** escala fraccionaria de los marcos (se dibujan a escala 1 y wlroots los amplía; 8.1.6), menú de ventana con clic derecho, mover una ventana maximizada arrastrándola, resaltar el botón bajo el cursor, atajo para ciclar ventanas (8.1.5, Super+Tab), foreign-toplevel (8.1.5).
- **Pendiente de probar en pantalla real (VM `ede-sid`):** apariencia con la fuente del sistema, FLTK y foot con marco del servidor, cambio de VT con ventanas.
