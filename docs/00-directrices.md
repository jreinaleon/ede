# EDE Desktop 3.0 — Directrices comunes

Valen para todos los repositorios. Cada repo tiene su `CLAUDE.md` con lo específico; si contradice este documento, manda este salvo que el `CLAUDE.md` diga lo contrario de forma explícita.

## 1. Proyecto
- Equinox Desktop Environment modernizado: **solo Wayland** (sin código X11), compositor **labwc ≥ 0.8.3**, **FLTK 1.4** parcheada (repo `ede-fltk`), **C++23**, C17.
- **Un repositorio por componente** (decisión de Jose, 2026-12-10), todos públicos bajo `jreinaleon`. Lista, dependencias y orden de compilación en `01-repositorios.md`.
- Objetivo a largo plazo: que **cada componente dependa solo de edelib** (`ede-core`); los applets, además, del SDK del panel. Lo que siga acoplado se anota en el `CLAUDE.md` del componente como pendiente.
- **Plataforma mínima: Debian 13** o una base igual o más nueva. Destinos: VM Debian 13, partición Debian 13 en hardware real, más adelante Linux Mint 27 (Ubuntu 26.04) como sesión adicional.
- Referencia de comportamiento: **Cinnamon** (el escritorio que usa Jose).

## 2. Forma de trabajar
1. **Una sesión = un repositorio** (o una tarea de uno). Al empezar, clonar `jreinaleon/ede` y leer este documento, `STATUS.md` (punto de retomada), `01-repositorios.md` y el `CLAUDE.md` del repo. Nada más salvo que la tarea cruce componentes.
2. Rama de trabajo `claude/<tema>` desde `main`. **Nunca** push a `main`: Jose prueba en la VM y fusiona con `--ff-only`.
3. Al terminar: actualizar el `CLAUDE.md` del repo (estado, pendientes, pruebas) en el mismo commit y `docs/STATUS.md` si cambia el punto de retomada.
4. Un cambio que toca dos repos: un commit en cada uno, y anotado en los dos `CLAUDE.md`. Cambios de la API de edelib o del SDK del panel: subir versión y avisar a los que dependen.
5. Las pruebas en la VM siguen `03-orden-pruebas.md`, de más a menos importante; los casos de cada componente están en su `CLAUDE.md` («Pruebas en la VM»).
6. **Toda la documentación vive en GitHub** (decisión de Jose, 2026-12-11): los documentos generales en `ede/docs/` y lo de cada componente en su `CLAUDE.md`. El proyecto de claude.ai solo tiene un documento que apunta aquí, y la memoria de Claude solo guarda punteros y preferencias de trabajo.

## 3. Idioma
- Conversación y documentos: **español**. Código, comentarios y commits: **inglés**.

## 4. Interacción con Jose
- **Una sola cosa a ejecutar por respuesta** (un comando o un bloque); `git --no-pager`.
- Salidas largas a un log con resumen (`> ~/x.log 2>&1; echo "EXIT=$?"; tail ...`). Scripts largos como descarga (los heredocs largos se corrompen al pegar en la consola de la VM; por SSH sí funcionan).
- VM: Debian 13 en VirtualBox, `ssh -p 2222 jose@127.0.0.1`; repos en `~/ede-work/repos/<repo>` (los antiguos `edelib-2.1` y `ede-2.1` siguen en `~/ede-work/src`); prefijo `~/ede-work/install`. tty1 arranca la sesión sola; desde SSH se relanza con `sudo systemctl restart getty@tty1`; programas contra la sesión con `WAYLAND_DISPLAY=wayland-0`.

## 5. Código
- Solo Wayland: integración por protocolos (layer-shell, foreign-toplevel, ext-workspace…) o la API de labwc (`edelib/LabwcSession.h`).
- RAII; nada de `new`/`delete` manuales en código nuevo salvo widgets FLTK con dueño. Quitar código muerto.
- Nada de shell con texto del usuario; lo privilegiado por D-Bus del sistema (logind, timedated, polkit). D-Bus con `edelib::EdbusConnection`; nada bloqueante en un callback (aplazar con `Fl::add_timeout(0, ...)`).
- **Degradar con elegancia**: sin un servicio o protocolo, ocultarse o avisar; nunca colgarse ni dejar huecos.
- Nada pesado en manejadores de señales (self-pipe y bucle principal).
- Cada programa con ventana: app_id = nombre del programa (`EDE_APPLICATION`) y un `.desktop` con ese nombre, instalado por su propio repo.
- Licencias: edelib LGPL-2+, resto GPL-2+.

- **Nada configurable en el código** (Jose, 2026-12-16): valores, teclas y textos van fuera; en el código solo salvaguardas. Configuración y textos en SQLite, detalle en `08-compositor.md` (secciones 2 y 3).
- **Seguridad al máximo** (Jose, 2026-12-16): compositor en C23 y el resto en C++23; en ambos, avisos estrictos, análisis estático, binarios endurecidos, ASan/UBSan y comprobación de toda entrada. Medidas en `08-compositor.md` (5.1).

## 6. Commits
- Pequeños y por tema; el cuerpo explica qué fallaba, por qué y cómo se probó. Identidad `Jose Reina Leon <jreinaleon@gmail.com>`; líneas de atribución de la sesión al final.

## 7. Compilar
- Todo: `ede/tools/build-all.sh --prefix DIR` (FLTK parcheada, ede-core y cada repo en orden).
- Un componente: `cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$P -DCMAKE_INSTALL_PREFIX=$P && cmake --build build && cmake --install build`.
- Instalar con `HOME` temporal si el componente copia algo a `~/Desktop` (ede-desktop).

## 8. Probar (antes de dar algo por hecho)
- **Nube**: labwc 0.7.1 y sway 1.9 headless (`WLR_BACKENDS=headless WLR_RENDERER=pixman`), weston headless (sin layer-shell); capturas con `grim`; entrada con **vinput** (ratón y teclado virtuales persistentes; `wlrctl`/`wtype` quitan el dispositivo tras cada orden y falsean las pruebas de menús y foco); buses D-Bus privados y servicios simulados; ASan/UBSan con prefijo aparte.
  - **Montarlo** (cada sesión de Claude empieza con el espacio vacío; no se conserva entre chats): `tools/cloud/setup.sh ede-desktop [otros componentes]` instala las dependencias y compila FLTK parcheada, ede-core, ede-data, los componentes pedidos y vinput en `~/ede-cloud` (`EDE_CLOUD`); unos 2 minutos. Repetirlo actualiza y recompila (FLTK solo la primera vez).
  - **Usarlo**: `. tools/cloud/env.sh` en cada shell; `tools/cloud/start.sh ede-desktop` arranca labwc headless (1280×720), vinput y el programa, con `HOME=$EDE_HOME` desechable y logs en `$EDE_CLOUD/log`; `tools/cloud/send.sh 'move 300 300\nclick right' 1` manda órdenes a vinput (`move`, `click [right|middle]`, `dclick`, `press`/`release` para arrastrar, `wheel N`, `key NOMBRE`, `type TEXTO`) y espera; `grim captura.png`.
  - Límites: labwc 0.7.1 no da el teclado a una capa `on_demand` al pulsarla (0.8.3 sí: probarlo en la VM); los procesos se paran al poco de terminar cada respuesta (volver a `start.sh`).
- **VM**: la sesión real; es la prueba que cuenta para fusionar.

## 9. Terminado
Compila sin avisos nuevos, pasan los tests (también con sanitizers), se ha probado el comportamiento, el commit explica causa y prueba, el `CLAUDE.md` está al día y la rama está en GitHub.

## 10. Componente nuevo
Repo propio `ede-<nombre>` (o `ede-applet-<nombre>`), creado a partir de la plantilla de `CLAUDE.md` de cualquier repo, con CI que llame al flujo reutilizable `jreinaleon/ede/.github/workflows/component.yml@main`; añadirlo a `01-repositorios.md` y a `tools/repos.txt`. Si solo necesita una ventana FLTK, sin edelib (como ede-calc), para que sirva en cualquier escritorio.
