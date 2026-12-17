# ede-appearance

Colores, estilo FLTK, tamaño de letra y tema de iconos en ~/.config/ede/ede-settings.conf; los programas EDE abiertos lo aplican al momento.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.3))
- ede-data

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Pruebas en la VM

- ⬜ (8.1.7) Grupo «Window frames» (solo con el compositor propio): cambiar colores y altura de la barra; las ventanas abiertas se redibujan al momento.
- ⬜ Cambiar colores, estilo, letra y tema de iconos; se aplica en caliente.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
