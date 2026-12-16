# EDE Desktop 3.0 — Repositorios

Un repositorio público por componente bajo `github.com/jreinaleon` (decisión 2026-12-10). Cada uno tiene su `CLAUDE.md` con descripción, dependencias, especificación, pendientes y pruebas. Orden de compilación en `tools/repos.txt`; todo de una vez con `tools/build-all.sh`.

El punto de retomada está en [`STATUS.md`](STATUS.md).

## Base

| Repo | Contenido | Depende de |
|---|---|---|
| `ede` | meta: estos documentos, `build-all.sh`, `make-deb.sh`, flujo de CI reutilizable, manual general | — |
| `efiler` | gestor de archivos, desde el efiler original (por portar) | ede-core |
| `ede-themes` | temas de ventanas de EDE 1.x, por convertir a temas de labwc | — |
| `ede-fltk` | FLTK 1.4.3 solo Wayland + parches 0001–0004 + `build-fltk.sh` | — |
| `ede-core` | edelib (núcleo, GUI, D-Bus) compartida, y el paquete CMake `ede-core` con las reglas comunes (`ede_program`, `ede_manual`, `ede_wayland_protocol`…) | ede-fltk |
| `ede-data` | temas de iconos edeneu, fondos, tipos MIME, `ede-settings.conf` | ede-core |
| `ede-session` | sesión labwc: `startede-labwc`, autostart, `rc.xml`, tema | ede-core (en ejecución: escritorio, panel, notificaciones) |

## Programas

| Repo | Qué es |
|---|---|
| `ede-about` | Acerca de EDE |
| `ede-appearance` | apariencia (colores, estilo, letra, iconos) |
| `ede-autostart` | arranque automático XDG |
| `ede-bug-tools` | ede-crasher y ede-bug-report |
| `ede-calc` | calculadora (solo FLTK, sin edelib) |
| `ede-conf` | centro de configuración |
| `ede-desktop` | escritorio (capa background) y enlaces por defecto |
| `ede-desktop-conf` | fondo e iconos del escritorio |
| `ede-dialog` | diálogos para scripts |
| `ede-help` | abre la ayuda en el navegador |
| `ede-image-view` | visor de imágenes |
| `ede-keyboard-conf` | distribución de teclado (entorno de labwc) |
| `ede-launch` | lanzador y servicio D-Bus de lanzamiento |
| `ede-notify-daemon` | notificaciones (capas) |
| `ede-preferred-applications` | aplicaciones preferidas |
| `ede-screen-lock` | bloqueo e inactividad (swaylock, swayidle, wlopm) |
| `ede-screensaver-conf` | configuración de la inactividad |
| `ede-shutdown` | salir, apagar, reiniciar (logind) |
| `ede-timedate` | fecha, hora y zona (timedated) |
| `ede-tip` | consejos del día |

## Panel y applets

`ede-panel` (capa top, carga de applets, Hider) instala el **SDK de applets**: `Applet.h`, `AppletHover.h` y `find_package(ede-panel-sdk 3.0)` con `ede_panel_applet()`. Los applets no usan nada más del panel.

| Repo | Qué es |
|---|---|
| `ede-applet-battery-monitor` | batería (UPower) |
| `ede-applet-clock` | reloj |
| `ede-applet-cpu-monitor` | CPU |
| `ede-applet-keyboard-layout` | distribución de teclado (banderas kbflags) |
| `ede-applet-mem-monitor` | memoria |
| `ede-applet-pager` | escritorios (ext-workspace-v1) |
| `ede-applet-quick-launch` | ejecución rápida |
| `ede-applet-start-menu` | menú de inicio XDG y su `ede-applications.menu` |
| `ede-applet-system-tray` | bandeja StatusNotifierItem |
| `ede-applet-taskbar` | barra de tareas (wlr-foreign-toplevel) |
| `ede-applet-volume` | volumen (wpctl/pactl) |

## Repositorios para Debian sid (lista aparte)

Lista en `tools/repos-next.txt`, fuera de `repos.txt` (`build-all.sh` y la CI de Debian 13 no la leen).

| Repo | Contenido |
|---|---|
| `ede-compositor` | compositor propio sobre wlroots 0.20, en C23 (plan en `08-compositor.md`); CI propia en `debian:sid` |

## Acoplamientos que quedan (objetivo: cada componente solo contra edelib)

- Applets → SDK del panel (inevitable, pero solo cabeceras y una función CMake).
- En ejecución: `ede-session` arranca escritorio, panel y notificaciones; el reloj abre `ede-timedate`; quick-launch, help y preferred-applications usan `ede-launch`; ede-launch llama a `ede-crasher`. Son dependencias de ejecución por nombre de programa, no de compilación.
- `ede-desktop` usa el fondo por defecto de `ede-data`.
- Nombres D-Bus `org.equinoxproject.*` compartidos (lanzador, apagado).

## CI

Cada repo llama a `jreinaleon/ede/.github/workflows/component.yml@main` (Debian 13: compila ede-fltk, ede-core y, para applets, ede-panel, y después el componente, con sus tests si los tiene). `ede-fltk` y `ede-core` tienen su propia CI. `ede-compositor` tiene su propia CI en `debian:sid` (necesita wlroots 0.20, que Debian 13 no trae) y no usa este flujo.
