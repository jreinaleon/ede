# ede-panel

Panel: capa top de layer-shell anclada abajo, carga de applets .so, Hider, y el SDK de applets (Applet.h, AppletHover.h, find_package(ede-panel-sdk)).

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-fltk
- ede-data

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- Applets en PREFIX/share/ede/panel-applets/*.so; orden en la clave `panel.applets` de `Db` (por defecto en `ede-core/data/defaults.sql`; el código ya no lleva lista). Configuración migrada a `Db` (2026-12-16): `panel.position`, `panel.width`, `panel.hider`, `panel.applets`; `save_config()` guarda la posición en la base del usuario.
- Alineación izquierda/derecha; RESIZABLE_H para el que ocupa el espacio libre (taskbar); un applet oculto o de anchura ≤ 0 no ocupa sitio.
- Los applets no usan símbolos del panel: piden una nueva colocación con EDE_PANEL_APPLET_RELAYOUT() (evento EDE_PANEL_EVENT_RELAYOUT).
- Escape nunca cierra el panel. Clic: si Fl::belowmouse() es el panel, el applet se busca por posición.
- Hider: el margen sale del ancho que configura el compositor. Si el compositor cierra la capa, se recrea en otra salida. SIGTERM por self-pipe.

## Pendiente

- Plegar con el Hider y luego cambiar la resolución puede dejar un margen mayor que la salida.
- Tras el Hider la superficie no recibe «enter» hasta que se mueve el ratón.
- Tooltips por elemento de menú (FLTK no los admite).

## Cómo probar

- Nube: labwc 0.7.1 y sway 1.9 headless, vinput para la entrada (no wlrctl/wtype, que quitan dispositivos), ASan/UBSan con el prefijo aparte.

## Pruebas en la VM

- ✅ Abajo, a todo el ancho, zona reservada.
- ⬜ Hider (plegar) y que vuelva a recibir el ratón; también a escala 1,5.
- ⬜ Super y Escape después de que otra ventana se haya llevado el foco (labwc 0.7.1 no devuelve el foco al panel).

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
