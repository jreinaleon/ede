# ede-fltk

FLTK 1.4.3 solo Wayland con los parches de EDE (layer-shell, cierre de menús de capas, tooltips sin entrada, seat sin wl_seat, coordenadas de los clics) y el script que la compila.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Compilar

```sh
./build-fltk.sh BUILD_DIR PREFIX && cmake --install BUILD_DIR/fltk
```

## Especificación

- build-fltk.sh BUILD_DIR PREFIX: clona release-$FLTK_TAG, aplica patches/*.patch con git am y compila (Wayland, sin X11 ni OpenGL, librerías compartidas).
- Estado en upstream y ramas del fork jreinaleon/fltk en README.md («Upstream status»).
- Lo que falle en un parche se corrige aquí y en la rama del fork con commits nuevos, sin reescribir wayland-layer-shell (enviada a FLTK).

## Pendiente

- Proponer 0003 (tooltips) y 0004 (seat sin wl_seat) a FLTK; 0001/0002 esperan revisión (no abrir PR hasta que lo pidan).
- Subir FLTK_TAG a 1.4.5 y comprobar si trae la protección de wl_keyboard_modifiers sin mapa de teclas (master la tiene).
- Posible fl_wl_layer_set_anchor() para plegar el panel sin depender del ancho de la salida.
- 1 px perdido con zoom de FLTK no entero (ceil); se podría recortar con wp_viewporter.

## Cómo probar

- Programa `test/wayland_layer_shell` de la rama `wayland-layer-shell` del fork: probado en la VM (labwc 0.8.3) el 2026-12-11; la prueba 8 (menú del fondo que se abría en su posición anterior tras cerrarlo con un clic fuera) dio lugar al 0005. Pendiente: repetirla en la VM con el 0005.

- Verificación completa del 2026-12-10 en docs/04-verificacion-parches-fltk.md del repo ede (escalado, ASan, ciclos de capa, weston, closed, menús).

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
