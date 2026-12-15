# ede-desktop-conf

Background and Icons: fondo y opciones de iconos del escritorio.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core ≥ 3.1 (edelib y reglas CMake; `single_instance()`)
- ede-desktop

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- **Instancia única** (`edelib::single_instance`): un segundo arranque (Background o Icons settings del escritorio con el cuadro abierto) no abre otra ventana; pasa su argumento al abierto, que cambia a esa pestaña (`--desktop` o sin argumento, como Background del menú del escritorio: Background; `--icons`; `--icons-behaviour`), y labwc pone delante el abierto.

## Pendiente

- Escribe label_font/label_fontsize obsoletas: pasar a label_fontname.

## Pruebas en la VM

- ⬜ Opciones de iconos (el fondo ya está probado).
- ⬜ Instancia única (doc 06, puntos 1 y 12): Background y luego Icons settings abren un solo cuadro, que pasa a la pestaña Icons y se pone delante (también minimizado).

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
