# ede-screen-lock

Bloqueo de pantalla (swaylock/gtklock/waylock, con `ext-session-lock`; atajo Super+L del compositor) e inactividad (ede-idle: swayidle + swaylock + `ede-output-power`). `ede-output-power --off|--on [SALIDA]|--list` (C, `wlr-output-power-management`) sustituye a wlopm.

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

- Bloqueo antes de suspender.

## Pruebas en la VM

- ⬜ Super+L bloquea con el compositor propio; `ede-output-power --off` apaga la pantalla y `--on` (o mover el ratón con `ede-idle`) la enciende.
- ⬜ Screen Lock y desbloqueo con contraseña.
- ⬜ Inactividad: bloqueo y apagado de pantalla tras el tiempo configurado.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
