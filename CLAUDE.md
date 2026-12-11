# ede-applet-start-menu

Menú de inicio XDG (y el menú ede-applications.menu con sus .directory y la entrada xterm).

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

- Lee $XDG_CONFIG_DIRS/menus/${XDG_MENU_PREFIX}applications.menu; respeta NoDisplay, Hidden, OnlyShowIn/NotShowIn, TryExec.
- Super abre el menú (FL_SHORTCUT, con cualquier foco del panel). Se cierra al pulsar fuera (parche FLTK 0002).
- Sin XDG_MENU_PREFIX=ede- el menú sale vacío.

## Pendiente

- Idiomas mezclados (Name[es] o traducir, aparcado).
- Iconos que faltan en el tema para algunas entradas.
- Búsqueda (opcional).

## Cómo probar

- xdg_menu_dump_for_test_suite vuelca el menú sin interfaz.

## Pruebas en la VM

- ✅ Abre, submenús, se cierra al pulsar fuera, submenú Settings.
- ⬜ Todas las entradas lanzan su programa.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
