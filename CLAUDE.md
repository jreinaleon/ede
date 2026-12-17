# ede-core

edelib, la biblioteca común de EDE Desktop 3.0 (núcleo, GUI y D-Bus), como librerías compartidas (`libedelib`, `libedelib_gui`, `libedelib_dbus`, SONAME 3), y el paquete CMake `ede-core` con las reglas comunes de todos los repos de componentes.

Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo `jreinaleon/ede`, carpeta `docs/`. Para trabajar aquí basta con este fichero y el código; consulta `docs/` solo si la tarea cruza componentes. Un cambio de API obliga a recompilar los que dependen: anotarlo en el commit y subir la versión.

## Depende de
- FLTK 1.4 parcheada (`ede-fltk`) para `edelib_gui`; PCRE2, SQLite ≥ 3.37 (`Db.h`; tablas STRICT), pugixml (parte de la API: `Xml.h`), libsystemd (sd-bus) para `edelib_dbus`; wayland-client y wayland-scanner para `edelib_gui` (`single_instance()`).

## Compilar y probar
```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && ctest --test-dir build --output-on-failure && cmake --install build
```
Suite en Release **y** con ASan/UBSan (`ASAN_OPTIONS=detect_leaks=1`): 0 errores, 0 fugas. El test `EdbusRoundTrip` necesita `dbus-daemon` (se salta sin él).

## Paquete CMake ede-core (`cmake/ede-coreConfig.cmake.in`, `cmake/EdeCore.cmake`)
- `find_package(ede-core 3.0)` da `ede::edelib`, `ede::edelib_gui`, `ede::edelib_dbus` (si hay sd-bus), `ede::fltk`, `ede::fltk_bare` (desde `fltk-config`, primero en el prefijo de ede-core).
- Directorios `EDE_*_DIR`, RPATH por defecto al `lib` de ede-core, un `config.h` mínimo (`PACKAGE_VERSION`, `PREFIX`…).
- Funciones: `ede_program()`, `ede_translation_strings()`, `ede_manual()` (asciidoc del sistema), `ede_wayland_protocol()`, `ede_require_layer_shell()`.

## Especificación
- **Db** (`Db.h`, 8.1.2 del compositor; plan en `ede/docs/08-compositor.md`, secciones 3 y 12): la configuración en SQLite, único código de EDE que habla con SQLite. Ve juntas la base del paquete (solo lectura, `PREFIX/share/ede/ede.db`, hecha al compilar con `ede-db-build` desde `data/schema.sql` y `data/defaults.sql`) y la del usuario (`~/.config/ede/ede.db`, solo lo que cambia y manda sobre el paquete; se crea con su directorio en la primera apertura con escritura). `get`/`get_long`/`list`, `set`/`unset`, `bindings`/`bind`/`unbind` (quitar un atajo del paquete guarda una fila con acción vacía). Sin importar `.conf`, sin `Config`. Claves de `defaults.sql` además de `keyboard.*`: `desktop.*`, `icons.*` y `panel.*` (8.1.3, usadas por `ede-desktop`, `ede-desktop-conf` y `ede-panel`). Consultas siempre con parámetros; modo defensivo, sin disparadores. El esquema (`data/schema.sql`, `PRAGMA user_version`) se incrusta en la biblioteca al configurar. Tests aparte, sin FLTK: `run_db_tests` (`ctest -R edelib-db`). **Aplicador** `ede-compositor-apply [--package F] [--user F]`: lee `Db`, manda al compositor por su socket (`$XDG_RUNTIME_DIR/ede-compositor-$WAYLAND_DISPLAY.sock`) los `keyboard.*` como `set` y los atajos como `bind`, y termina con `ready` (también si la base no se puede leer, para que el compositor no espere); salida 0 todo aplicado, 1 algo rechazado, 2 sin conexión. Lo lanza el compositor (`--applier`); la prueba de extremo a extremo está en `ede-compositor/tests/applier.sh` (`EDE_CORE_TOOLS` = `build/tools` de aquí).
- **Núcleo**: Config (claves exactas; leer nunca modifica; se retirará cuando el último programa esté migrado a `Db`), Resource (XDG), Run (`run_sync`/`run_async` sin límite de longitud, comillas como un shell mínimo, sin expansiones), File, DesktopFile, MimeType (xdgmime), Regex (PCRE2), DateTime, Xml (pugixml; acepta la cabecera antigua `<? xml`), LabwcSession (entorno de labwc, SIGHUP a `LABWC_PID`), **CompositorSession** (3.3, 8.1.7: `compositor_session()`, `compositor_command()` por el socket del compositor, `compositor_setting()`/`compositor_setting_set()` (base de datos de usuario + `set` al compositor; para `keyboard.layout/variant/options` sin valor se usa el teclado del sistema, `/etc/default/keyboard`), `compositor_binding_set()`/`_remove()`; `ede-compositor-apply` también manda `pointer.*`, `touchpad.*` y `cursor.*`, y no hay distribución por defecto en `defaults.sql`), IconTheme según la especificación (PNG, SVG, XPM; tema elegido → padres → edeneu → hicolor; por defecto Papirus).
- **GUI**: `edelib::Window` (lee `ede-settings.conf`; `foreign_callback_call("ede-settings")` lo recarga), `EDE_APPLICATION` (app_id = nombre del programa), IconLoader, menús sobre los de FLTK, MessageBox, ForeignCallback (sockets Unix abstractos), selectores de fuente e icono. Solo Wayland. MessageBox: tamaño fijo (`size_range(w, h, w, h)`); en `input()` y `password()` el OK es `Fl_Return_Button` (Intro en el campo confirma).
- **Instancia única** (`SingleInstance.h`, desde 3.1): `single_instance(name, argc, argv)` al principio de `main()`. El primero reserva un socket Unix abstracto (`edelib-single-instance/<uid>/<name>`, lo libera el kernel al salir, también si se cae) y lo atiende desde el bucle de FLTK. Un segundo arranque le manda sus argumentos (`single_instance_callback()`), pide a labwc que ponga delante la ventana con ese app_id (wlr-foreign-toplevel-management, con conexión Wayland propia: la restaura si está minimizada y la activa) y devuelve false para salir. `toplevel_raise(app_id, title)` pone delante una ventana concreta con el mismo protocolo (FLTK 1.4 no tiene xdg-activation). Si el socket falla, devuelve true (mejor dos ventanas que ninguna). Usada por `ede-desktop-conf` y `ede-keyboard-conf`.
- **D-Bus (Edbus sobre sd-bus)**: cada `EdbusConnection` con su conexión privada; filtro único y `AddMatch`; integración con `Fl::add_fd`; arrays de tipos básicos conservan su tipo; una conexión no sirve en el hijo de un `fork()`; nada bloqueante en un callback.

## Pendiente
- `icon_chooser()` decodifica todos los iconos del tamaño antes de mostrarse, en un bucle modal (con Papirus, ~19 000 SVG: minutos). `ede-desktop` ya no lo usa (tiene su `IconPicker`); retirarlo o reescribirlo igual si nadie más lo necesita.
- Instancia única en el resto de cuadros y programas de configuración (doc 06, punto 1).
- Maximizar: `size_range(w, h, w, h)` no lo impide en labwc (ver `ede/docs/06-problemas-vm.md`, punto 2).
- Punto 5 del plan de dependencias, poco a poco: File/Directory/FileTest/TempFile → `std::filesystem`; DateTime → `std::chrono`; Debug/StrUtil/Functional/Missing → estándar; DirWatch solo inotify.
- 4.3 (RAII): DesktopFile, MimeType, DirWatch, TempFile, `EdbusData`, `MenuItem.cpp`.
- Iconos: nombres estándar freedesktop, iconos propios también en hicolor, caché `icon-theme.cache`.
- `realloc` sin comprobar en `Missing.c` (scandir).
- Menú XDG: partes sin implementar (Merge*, Move, LegacyDir…).
- Arrays y diccionarios vacíos de tipos compuestos en Edbus.
- HiDPI: escala de FLTK y tamaños de iconos.
- Referencias a equinox-project.org en `doc/Mainpage.dox` (decisión sobre upstream).

## Pruebas en la VM
- ⬜ Servicios reales por D-Bus: UPower (batería), logind (salir, apagar), timedated (ede-timedate).

## Normas
- Comentarios del código y mensajes de commit en inglés. Solo Wayland. Plataforma mínima Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
