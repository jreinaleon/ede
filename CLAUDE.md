# ede-desktop

Escritorio: capa background de layer-shell con fondo, iconos de ~/Desktop y menú contextual; enlaces por defecto (desktop-links).

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core ≥ 3.1 (edelib y reglas CMake; `toplevel_raise()`)
- ede-data
- ede-fltk

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- Configuración en `edelib::Db` (sin `.conf`, migrado 2026-12-16): claves `desktop.*` (`color`, `wallpaper_use`, `wallpaper`, `wallpaper_mode`) e `icons.*` (`label_*`, `one_click_exec`); los valores por defecto, con un fondo que existe, están en `ede-core/data/defaults.sql` (un fondo sin directorio es uno de los instalados en `wallpapers/`). Las posiciones de los iconos van a la base del usuario como `icons.pos.NOMBRE.x` / `.y`. Se relee la base entera al recibir el aviso de `ede-desktop-conf`. Probado en headless sobre `ede-compositor` (valor por defecto y valor del usuario); pendiente: arrastrar un icono y ver que se guarda.
- Si el compositor cierra la capa (su salida desaparece) la vuelve a crear en otra salida, reintentando cada segundo.
- SIGTERM: el manejador solo escribe en un self-pipe; el cierre se hace en el bucle principal.
- Cuadros (Create/Edit launcher y selector de iconos) **no modales**: el escritorio sigue respondiendo con ellos abiertos. Un solo cuadro de lanzador a la vez: si está abierto, pedirlo otra vez (Create launcher o Edit) lo pone delante donde esté, con lo escrito, también si está minimizado, y al selector de iconos encima (`edelib::toplevel_raise`, por app_id y título). Los menús del escritorio y de los iconos se anclan a la capa del escritorio pasando su botón a `popup()`; sin él, FLTK los cuelga de la última ventana enfocada (un cuadro abierto) y se cierran solos. Solo los `DesktopIcon` son seleccionables (`dynamic_cast`), porque edelib añade un botón oculto al escritorio mientras hay un menú abierto.
- **Selector de iconos** (`IconPicker.cpp`, sustituye a `edelib::icon_chooser`, que decodificaba los ~19 000 SVG de 64×64 de Papirus antes de mostrarse, en un bucle modal: congelaba el escritorio y dejaba las imágenes en la caché). Ahora solo se listan los nombres del tema; cada icono se decodifica al hacerse visible, desde un idle de 15 ms como máximo, escalado a 48 px, y se suelta la imagen grande. Categorías por el directorio (apps, places, devices, mimetypes…), búsqueda mientras se escribe, teclado (flechas, RePág/AvPág, Inicio/Fin, Intro) y doble clic; Browse con `Fl_File_Chooser` y callback (sin bucle anidado). Devuelve el nombre del tema o la ruta del fichero. Se crea la primera vez y se reutiliza.
- Opciones de iconos: al recibir la configuración nueva (`ede-desktop-conf`) se vuelven a medir las etiquetas de todos los iconos, así que fuente, tamaño y ancho se aplican al momento. «Engage with just one click» (`one_click_exec`): un clic con el botón izquierdo abre el icono (no tras arrastrarlo ni con Mayús); sin la opción, doble clic.
- **Renombrar en la etiqueta**, como en Cinnamon: un clic en la etiqueta del icono ya seleccionado (solo, y sin «un clic» para abrir) o F2 ponen en lugar de la etiqueta (que no se dibuja mientras tanto) un campo transparente de varias líneas, con su fuente, su ancho, sus colores y un borde de puntos (con fondo si las etiquetas lo tienen; `draw_rename_field()` redibuja lo de debajo en cada cambio), el nombre seleccionado y la altura justa, que crece al escribir; Intro o un clic fuera lo aplican, Escape lo cancela; un doble clic en la etiqueta abre el icono (el cambio de nombre espera 0,5 s). La etiqueta se dibuja fuera del widget del icono: un clic en ella cuenta como clic en el icono (`label_below_mouse()`). Necesita que labwc dé el teclado a la capa del escritorio al pulsar en ella (`on_demand`): 0.8.3 sí, 0.7.1 (nube) no.
- Menú de un icono: Open, Edit (solo lanzadores), Rename... y Delete. Rename: un lanzador cambia su Name (del idioma actual) y conserva el fichero; una carpeta se renombra en disco (no si el nombre ya existe o lleva «/») y conserva su posición.
- Create launcher: títulos «Create launcher» y «Edit launcher», como las entradas del menú; icono por defecto `application-x-executable` (el estándar de freedesktop, con Papirus un engranaje) y, si no está, `empty` del tema de EDE (un documento en blanco, que parecía «sin icono»); si no hay ninguno, el botón dice «Choose icon...» y se guarda igual. Tamaño fijo con `size_range(w, h, w, h)` e Intro en un campo confirma (OK es `Fl_Return_Button`).

- **Iconos que no se solapan (8.1.7):** un icono ocupa su caja y la etiqueta bajo ella; `Desktop::place_free()` conserva el sitio pedido si está libre y si no toma la celda libre de la rejilla (la de `arrange_icons()`) más cercana. Se aplica a un icono nuevo sin posición guardada y al soltar iconos arrastrados. Una posición guardada se respeta tal cual al cargar. Probado en headless sobre `ede-compositor` (8 iconos nuevos sin solaparse; un icono soltado sobre otro va a la celda libre más cercana).

## Pendiente

- Create launcher: retoques que pida Jose (botón del icono que no parece pulsable, «Use startup notification» inútil en Wayland, elegir un programa instalado como en Cinnamon). Los botones «...» de Execute y Working directory siguen con `fl_file_chooser`/`fl_dir_chooser` (bucle modal anidado: el escritorio se redibuja pero no recibe clics mientras están abiertos).
- Maximizar: `size_range(w, h, w, h)` no lo impide (doc 06, punto 2): labwc maximiza igual y xdg-shell obliga al cliente a aceptar el tamaño. Pendiente de la decisión de Jose y de labwc#1294.
- Con un cuadro modal de edelib abierto (`ask`, `input`, `alert`: bucle anidado), SIGTERM no cierra el escritorio hasta que se cierra el cuadro (el self-pipe solo se atiende en el bucle principal).
- Opcional: llevar el selector a edelib (sustituir `IconChooser`) si otro componente lo necesita.
- fix_position(): no tapar los iconos con el panel (zona del panel y etiqueta) y devolverlos a su sitio cuando el área vuelve a crecer.
- Fondo en multimonitor y HiDPI.

## Cómo probar

- Nube: labwc headless, capturas con grim; entrada con vinput (ratón y teclado virtuales persistentes).

## Pruebas en la VM

- ⬜ (8.1.7) Iconos que no se solapan: crear varios lanzadores nuevos y soltar un icono sobre otro; va a la celda libre más cercana.
- ✅ Fondo (imagen y color), iconos (doble clic, arrastrar), menú contextual.
- ✅ Create launcher: título, engranaje por defecto, y pedirlo otra vez con el cuadro abierto lo pone delante en su sitio, con lo escrito y con el foco (VM 2026-12-15).
- ⬜ Que el lanzador creado funcione.
- ✅ Selector de iconos (doc 06, punto 4; VM 2026-12-15; probado también en la nube, labwc 0.7.1 + Papirus, con ASan/UBSan): se abre en menos de medio segundo; búsqueda, categorías, «All icons», teclado, doble clic y Browse; el menú del escritorio y el de un icono funcionan con el cuadro y el selector abiertos; con el cuadro abierto, Create launcher o Edit lo ponen delante donde está, con lo escrito (también minimizado).
- ✅ Create folder con Intro (doc 06, punto 5; VM 2026-12-15; arreglo en ede-core, `input()` con OK `Fl_Return_Button`).
- ✅ Renombrar en la etiqueta (clic en la etiqueta del icono seleccionado, F2; campo transparente) y con Rename... (lanzador y carpeta), un clic, fuente, tamaño y ancho de etiqueta, sin restos al deseleccionar (doc 06, puntos 8–10 y 17; VM 2026-12-15).
- ⬜ Arrange icons, borrar iconos.
- ⬜ Icono del lanzador «Calculator»: su icono y no el genérico.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
