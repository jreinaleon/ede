# EDE Desktop 3.0 — Problemas encontrados en la VM

Informe de Jose del 2026-12-15 (VM de trabajo, sesión labwc), repartido por componente. Cuando se arregle un punto, se pasa al `CLAUDE.md` de su repo («Pruebas en la VM») y se marca aquí.

Leyenda: ❌ falla · 🔧 arreglado en una rama, por probar en la VM · 💡 mejora pedida · ✅ funciona · ❓ por aclarar · 🔍 causa probable (leída en el código, sin confirmar).

## Comunes a varios componentes

1. ✅ **Varias instancias del mismo cuadro.** Probado en la VM en `ede-desktop-conf` y `ede-keyboard-conf` (2026-12-15); falta el resto de cuadros. Pulsar varias veces la bandera del panel abre varios `ede-keyboard-conf`; `ede-desktop-conf` también admite varias.
   - 🔍 `ede-applet-keyboard-layout` (`KeyLayout.cpp`) llama a `run_async("ede-keyboard-conf")` en cada clic, sin comprobar nada.
   - **Hecho (2026-12-15):** `edelib::single_instance()` en `ede-core` 3.1 (rama `claude/single-instance`, sobre la de Intro en Create folder). No usa D-Bus, como se proponía: el primero reserva un socket Unix abstracto por usuario y programa; un segundo arranque le pasa sus argumentos, pide a labwc que ponga delante la ventana con ese app_id (wlr-foreign-toplevel-management, también si está minimizada) y sale. FLTK 1.4.3 no tiene xdg-activation. Aplicado en `ede-desktop-conf` (cambia a la pestaña pedida) y `ede-keyboard-conf`, ramas `claude/single-instance`. Probado en la VM (2026-12-15).
   - Falta aplicarlo al resto de cuadros y programas de configuración que no deban abrirse dos veces (`ede-appearance`, `ede-timedate`, `ede-preferred-applications`, `ede-screensaver-conf`, `ede-about`, `ede-conf`…): dos líneas en cada `main()` y `find_package(ede-core 3.1)`.
2. ❌ **Cuadros de diálogo y calculadora maximizables**: al maximizar queda una gran zona vacía. No deberían poder maximizarse.
   - 🔍 En Wayland, una ventana FLTK sin `resizable()` no impide que labwc la maximice. `ede-calc` no llama a `size_range()`. Arreglo probable: `size_range(w, h, w, h)` (mínimo = máximo), que se traduce en el tamaño mínimo y máximo de xdg-toplevel.
   - **Comprobado (2026-12-15, nube, labwc 0.7.1):** `size_range(w, h, w, h)` **no impide maximizar**. FLTK manda `set_min_size` y `set_max_size` iguales y labwc maximiza igualmente; el protocolo (xdg-shell, estado *maximized*) obliga al cliente a aceptar el tamaño, así que la ventana crece y queda la zona vacía. Queda puesto en los cuadros de `ede-desktop` (Create launcher) y en todos los `MessageBox` de edelib (`input`, `ask`, `alert`), porque es la señal de «tamaño fijo» que se discute en labwc#1294. Lo único que podría hacer el cliente es pedir `unset_maximized` al recibir la maximización (`Fl_Window::un_maximize()`), con un parpadeo: **decisión de Jose**.
   - Revisar todos los programas con ventana de tamaño fijo (`ede-calc`, cuadros de `ede-desktop`, los `*-conf`, `ede-dialog`, `ede-about`…). Candidato a norma en `00-directrices.md`.
   - En EDE 2 estos cuadros solo tenían el botón de cerrar; lo ideal sería **minimizar y cerrar**. labwc (0.8.3 y `master` del 2026-12-13) no lo permite: los botones de la barra de título son los mismos para todas las ventanas (`<titlebar><layout>` de `rc.xml`), ninguna regla de ventana quita el de maximizar, y aunque trata como diálogo una ventana con tamaño mínimo igual al máximo (`xdg.c`), la deja maximizar.
   - **Decisión de Jose (2026-12-15):** hacer solo lo nuestro, fijar el tamaño con `size_range(w, h, w, h)` en cada programa (la ventana no crece y no quedan zonas vacías; por comprobar), y **consultar a labwc** si piensan ocultar el botón de maximizar o impedir maximizar las ventanas de tamaño fijo. Si lo tienen previsto, esperamos a su solución sin desarrollar nada más (ni parche propio de labwc ni decoración del cliente). La consulta va en la incidencia abierta [labwc#1294](https://github.com/labwc/labwc/issues/1294) («Indicating un-resizable windows»), donde un mantenedor (johanmalm) ya propuso usar mínimo = máximo como señal y vio bien quitar el botón de maximizar; otro (Consolatis) no quiere impedir que el usuario redimensione.
3. 💡 **Hace falta un gestor de archivos sencillo** para comprobar las opciones que se van probando (carpetas, lanzadores, abrir con…). Decisión de Jose (2026-12-15): se adelanta `efiler` (n.º 2 del catálogo), empezando por el port del original.

## `ede-desktop`

4. ✅ **Create launcher: el cuadro se congela al pulsar el icono para cambiarlo.** Arreglado en la rama `claude/icon-picker` de `ede-desktop` y probado en la VM (2026-12-15), con los retoques pedidos: título como el menú, engranaje por defecto, y al pedirlo otra vez se pone delante en su sitio, con lo escrito y con el foco. Después, al abrir el menú del panel, el escritorio se queda solo con el fondo y desaparecen los iconos. El resto del cuadro funciona.
   - 🔍 El botón abre `edelib::IconChooser` (`IconDialog.cpp`) dentro del propio proceso `ede-desktop`; si se bloquea, se bloquea también el escritorio.
   - Decisión de Jose (2026-12-15): ese botón debe abrir un **selector de iconos**. El EDE original tenía uno, pero el diseño queda libre: se puede hacer uno nuevo como mejor encaje.
   - **Causa confirmada:** el tema es Papirus, con unos 19 000 SVG de 64×64; `icon_chooser()` los decodificaba todos antes de mostrar la ventana, dentro de un bucle modal del propio escritorio, y los dejaba en la caché de imágenes.
   - **Hecho:** selector nuevo no modal (`IconPicker.cpp`): lista solo los nombres y decodifica cada icono al hacerse visible, poco a poco; categorías, búsqueda, teclado, doble clic y Browse. El cuadro del lanzador deja de ser modal (el escritorio sigue respondiendo), es uno solo a la vez, de tamaño fijo, e Intro confirma. Arreglado de paso: el menú del escritorio y el de los iconos se abrían mal con un cuadro del escritorio abierto.
5. ✅ **Create folder**: pulsar Intro al terminar de escribir el nombre no crea la carpeta ni cierra el cuadro.
   - Causa: en `edelib::input()` el OK era un botón normal. Arreglado en `ede-core` (OK como `Fl_Return_Button`, también en `password()`), commit `4a18f59` en la rama `claude/messagebox-enter-fixed-size`. Probado en la nube.
6. ✅ Arrange icons.
17. ✅ **Los iconos del escritorio no se pueden renombrar** (Jose, 2026-12-15): la entrada estaba desactivada en el código. Ahora Rename... en el menú del icono (lanzador: su Name; carpeta: en disco) y, como en Cinnamon, en la propia etiqueta: un clic en la etiqueta del icono seleccionado o F2.

7. 💡 Como en Cinnamon: **tamaño de los iconos**, **criterios de orden** (nombre, tipo, fecha…), **orientación** de la colocación y **activar o desactivar la ordenación automática**.

## `ede-desktop-conf` (Icons settings)

Arreglos de 8–10 (2026-12-15) en las ramas `claude/icon-options` de `ede-desktop` y `ede-desktop-conf` y `claude/font-chooser-size` de `ede-core` (3.1.1): la fuente se guarda por nombre (`label_fontname`), `font_chooser()` devolvía tamaño 0 y no abría en la fuente actual, el escritorio no volvía a medir las etiquetas al recargar y el clic único no estaba implementado. Probado en la nube.

8. ✅ **Fuente y tamaño de la etiqueta no cambian nada**, y al cerrar y volver a abrir el cuadro vuelven a los valores por defecto.
   - 🔍 Ya anotado en los dos `CLAUDE.md`: el cuadro escribe `label_font`/`label_fontsize` (obsoletas) y `ede-desktop` da prioridad a `label_fontname`. Revisar también la carga de esos valores al abrir el cuadro.
9. ✅ **Ancho de etiqueta** sin efecto al aumentarlo.
   - 🔍 `DesktopIcon::update_label_font_and_size()` toma `label_maxwidth`, pero `fl_measure()` lo vuelve a calcular a partir del texto.
10. ✅ **«Engage with just one click»** sin efecto.
    - 🔍 `ede-desktop` lee `one_click_exec`, pero ningún código lo usa: no está implementado.
11. ✅ Colores de etiqueta y de fondo, mostrar u ocultar etiquetas, fondos de pantalla y el resto de opciones del escritorio.
12. ✅ Admite varias instancias (punto 1). Probado en la VM: un solo cuadro, que cambia a la pestaña pedida (Background sin argumento).

## `ede-applet-keyboard-layout` / `ede-keyboard-conf`

13. ✅ Varias instancias al pulsar la bandera (punto 1). Probado en la VM (2026-12-15).
17. ❓ **La bandera y la distribución del teclado salen en inglés (EE. UU.) aunque el sistema está en español** (Jose, 2026-12-17, sesión sobre `ede-compositor`; `localectl`: `X11 Layout: es`, `LANG=es_ES.UTF-8`).
    - 🔍 Causa probable: el valor por defecto de `keyboard.layout` en `ede-core/data/defaults.sql` es `us` y ningún componente lee la configuración del sistema (localectl/`/etc/default/keyboard`) para sembrarlo. Con labwc lo leía `ede-session`/el entorno de labwc; al pasar al compositor propio ese paso se perdió. **Revisar por qué no lee bien la configuración del sistema** (en 8.1.x o en la migración a `Db`): sembrar el valor desde el sistema en el primer arranque, y que la bandera del applet siga lo que de verdad usa el compositor.

## `ede-session`

14. ❓ **No aparece la pantalla de carga al entrar.**
    - 🔍 No se debe a la velocidad: en EDE 3.0 no hay ninguna pantalla de carga. La de `evoke` no se usa en la sesión labwc, y en `ede-session` solo hay una regla para ventanas de tipo splash en `rc.xml`. Falta decidir si se quiere una.

## `ede-screen-lock`

15. ✅ **El bloqueo funciona**: al escribir la contraseña, un círculo gris central se ilumina en verde por tramos; con Intro se vuelve al escritorio. Sigue pendiente lo de `STATUS.md`: que no salga en blanco (fondo de EDE o color oscuro).

## `ede-panel` y applets

16. ✅ El panel y los applets funcionan; el menú de inicio lanza los programas y se abren.
18. ❓ **Tras cambiar a otro tty y volver, el panel ocupa toda la pantalla** (Jose, 2026-12-17, compositor propio en la VM `ede-sid`; los applets quedan centrados en vertical).
    - 🔍 Al cambiar de consola desaparece la salida y el compositor cierra las capas; `ede-panel` reintenta cada segundo y, sin pantalla, pide `set_size(0, 0)`. Reproducido una vez en headless quitando la única salida y volviéndola a añadir (después no se repitió: depende del momento). Pendiente: no crear la superficie sin salida o con alto 0 en `ede-panel`, y rechazar o limitar en el compositor un alto 0 sin los dos anclajes.
