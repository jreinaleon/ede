# ede-launch

Lanzador (Run Program… y lanzamientos de EDE) y servicio D-Bus org.equinoxproject.Launch.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-bug-tools

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- El hijo hereda stdin/stdout/stderr; argumentos sin límite; orden vacía = «no encontrado».
- Aplicaciones preferidas por defecto: x-terminal-emulator y x-www-browser.

## Pendiente

- xdg-activation como sustituto de startup-notification (FLTK 1.5).
- Nombre D-Bus org.equinoxproject.* según la decisión sobre upstream.

## Pruebas en la VM

- ⬜ Run Program…

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
