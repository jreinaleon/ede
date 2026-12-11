# ede-applet-volume

Volumen con wpctl o pactl: deslizador emergente, rueda ±5 %, clic central silencia, clic derecho mezclador (pavucontrol).

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-panel instalado, por su SDK (find_package(ede-panel-sdk 3.0))

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- La ventana emergente es un tooltip de FLTK con POPUP y un widget de fondo que recibe el ratón (si no, FLTK la redimensiona como tooltip y en un xdg_popup es error de protocolo).
- Oculto si no hay herramienta de sonido.

## Pendiente

- Escuchar cambios en vez de sondear (pactl subscribe o PipeWire).
- ede-mixer propio (catálogo n.º 7).

## Cómo probar

- wpctl falso que guarda el estado en un fichero.

## Pruebas en la VM

- ✅ Deslizador, rueda, globo, silencio, mezclador, sombreado.
- ⬜ Posición del deslizador a escala 1,5.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
