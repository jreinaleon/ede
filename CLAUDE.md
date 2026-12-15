# ede-session

Sesión labwc: startede-labwc, autostart, rc.xml, menu.xml y tema EDE de labwc.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-desktop
- ede-panel
- ede-notify-daemon
- ede-autostart

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- startede-labwc: PATH y XDG_* del prefijo, XDG_CURRENT_DESKTOP=EDE, XDG_MENU_PREFIX=ede-, FLTK_BACKEND=wayland, teclado de /etc/default/keyboard si no hay XKB_DEFAULT_*, WLR_RENDERER=pixman en VM; exec labwc.
- autostart: ede-desktop, ede-panel, ede-notify-daemon y ede-autostart.
- rc.xml (labwc ≥ 0.8): 4 escritorios, atajos, skipTaskbar para las ventanas de EDE.
- **Dónde se configura labwc:** la configuración de EDE está en este repo (`rc.xml`, `menu.xml`, `autostart.in`, `themerc`) y se instala en `PREFIX/etc/xdg/labwc` (el tema en `PREFIX/share/themes/EDE/labwc`). El usuario la completa en `~/.config/labwc` (`rc.xml`, `environment`). `startede-labwc` arranca labwc con `--merge-config`: se lee primero la del sistema y luego la del usuario, cuyos valores ganan. Sin esa opción labwc lee solo el primer `rc.xml` que encuentra, y uno de usuario (el que crea labwc-tweaks solo con lo que cambia) anula toda la configuración de EDE.
- Colocación de ventanas nuevas: `<placement><policy>cascade</policy>` (la primera centrada, las siguientes desplazadas). Con `automatic` todos los cuadros salían arriba a la izquierda.
- **labwc-tweaks** (herramienta oficial de configuración de labwc, Qt6; versión 0.2.0) escribe solo en `~/.config/labwc/rc.xml` y `~/.config/labwc/environment`: tema de labwc (nombre, esquinas, sombras, botones de la barra de título, decoración maximizada, icono por defecto), comportamiento (colocación, foco, ajuste a bordes, resistencia, tamaño al redimensionar, lupa, escritorios), ratón y táctil (libinput por dispositivo), teclado (repetición, bloq. núm., distribución y opciones con `XKB_DEFAULT_*`), cursor (`XCURSOR_THEME`, `XCURSOR_SIZE`) y atajos. Los cuadros de EDE no deben duplicar esos ajustes; lo que EDE configure de labwc tiene que convivir con esos dos ficheros (ver `ede/docs/07-configuracion-labwc.md`).
- VM: tty1 con autologin y ~/.bash_profile que lanza startede-labwc; relanzar con sudo systemctl restart getty@tty1; log en /tmp/startede-labwc.log.

## Pendiente

- Agente de polkit en el autostart si la sesión no tiene ninguno (ede-timedate, apagar).
- Documentación de labwc en lugar de la de pekwm.

## Cómo probar

- Solo la VM es fiable para rc.xml (labwc 0.8.3); en la nube labwc 0.7.1 headless sirve para protocolos.

## Pruebas en la VM

- ✅ Colocación `cascade` (cuadros centrados) y labwc con `--merge-config`: escritorios y atajos de EDE siguen funcionando (2026-12-15).

- ⬜ Autostart de ~/.config/autostart y /etc/xdg/autostart (OnlyShowIn/NotShowIn/Hidden).
- ⬜ Cambio de resolución en caliente: escritorio y panel se adaptan.
- ⬜ Teclado español en todas las ventanas y en el bloqueo.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
