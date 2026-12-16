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

- Fuente de la etiqueta: se guarda como `label_fontname` («cara tamaño», p. ej. `Bitter Bold 18`), que es lo que lee `ede-desktop`, y se vuelve a leer con `font_cache_find()`; el campo muestra cara y tamaño. Ya no escribe `label_font`/`label_fontsize` (números de fuente que solo valen en el proceso que listó las fuentes).

## Pendiente

- Opciones de iconos como en Cinnamon (doc 06, punto 7).

## Pruebas en la VM

- ✅ Opciones de iconos (doc 06, puntos 8–10; VM 2026-12-15): fuente y tamaño se aplican al momento y se conservan al reabrir; ancho de etiqueta; un clic.
- ✅ Instancia única (doc 06, puntos 1 y 12; VM 2026-12-15): Background e Icons settings abren un solo cuadro, que cambia de pestaña y se pone delante con el foco.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.

## Configuración
Migrado a `edelib::Db` (2026-12-16, sin `.conf`): lee y guarda las claves `desktop.*` e `icons.*` (ver `ede-desktop/CLAUDE.md`); los valores por defecto ya no están en el código sino en `ede-core/data/defaults.sql`. Probado: arranca y muestra el color de la base del usuario; falta probar Aceptar/Aplicar en la VM.
