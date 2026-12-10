# ede-about

Ventana «Acerca de EDE».

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Pendiente

- Reescribir el contenido: EDE Desktop 3.0, autores originales y nuevos, novedades (Wayland/labwc, FLTK 1.4) y enlaces.
- Referencias a equinox-project.org: pendiente decidir si se propone como EDE 3 a los autores originales o se usan los enlaces propios

## Pruebas en la VM

- ⬜ About EDE (contenido pendiente de reescribir).

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
