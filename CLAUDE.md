# ede-desktop

Escritorio: capa background de layer-shell con fondo, iconos de ~/Desktop y menú contextual; enlaces por defecto (desktop-links).

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-data
- ede-fltk

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- Configuración por defecto en PREFIX/etc/xdg/ede/ede-desktop.conf con un fondo que existe.
- Si el compositor cierra la capa (su salida desaparece) la vuelve a crear en otra salida, reintentando cada segundo.
- SIGTERM: el manejador solo escribe en un self-pipe; el cierre se hace en el bucle principal.

## Pendiente

- Create launcher: retoques que pida Jose (título «Create desktop icon» frente a «Create launcher», botón del icono que no parece pulsable, «Use startup notification» inútil en Wayland, elegir un programa instalado como en Cinnamon).
- fix_position(): no tapar los iconos con el panel (zona del panel y etiqueta) y devolverlos a su sitio cuando el área vuelve a crecer.
- ede-desktop-conf escribe claves obsoletas label_font/label_fontsize.
- Fondo en multimonitor y HiDPI.

## Cómo probar

- Nube: labwc headless, capturas con grim; entrada con vinput (ratón y teclado virtuales persistentes).

## Pruebas en la VM

- ✅ Fondo (imagen y color), iconos (doble clic, arrastrar), menú contextual.
- ⬜ Create launcher (retoques) y que el lanzador creado funcione.
- ⬜ Create folder, Arrange icons, Icons settings; renombrar y borrar iconos.
- ⬜ Icono del lanzador «Calculator»: su icono y no el genérico.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
