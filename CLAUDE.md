# ede-keyboard-conf

Distribución de teclado. Con el compositor de EDE guarda `keyboard.layout` en la base de datos y se lo manda al compositor (`edelib::compositor_setting_set`); con labwc escribe XKB_DEFAULT_LAYOUT en ~/.config/labwc/environment y reconfigura labwc.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core ≥ 3.3 (`CompositorSession.h`; edelib y reglas CMake; `single_instance()`)
- ede-session

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- Lee las distribuciones de evdev.lst (xkb-data).
- **Instancia única** (`edelib::single_instance`): cada clic en la bandera del panel arranca el programa; si ya está abierto, no abre otro y labwc pone delante el abierto.

## Pruebas en la VM

- ⬜ (8.1.7) Con el compositor propio: cambiar la distribución se aplica al momento y la bandera del panel la sigue; sin distribución guardada, sale la del sistema (español).
- ⬜ Cambiar la distribución; la bandera del panel y labwc la siguen.
- ✅ Instancia única (doc 06, puntos 1 y 13; VM 2026-12-15): varios clics en la bandera abren un solo cuadro, que se pone delante (también minimizado).

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
