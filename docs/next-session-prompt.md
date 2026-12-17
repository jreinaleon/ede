# Prompt for the next session (written 2026-12-17, end of the 8.1.6 session)

Paste the block below as the first message of the new chat.

```
Buenas. Sigue con el punto 8.1.7 del proyecto EDE (compositor propio): paridad y entrega.

Empieza leyendo, según el CLAUDE.md de ~/ede-work/repos/ede: docs/00-directrices.md, docs/STATUS.md, docs/01-repositorios.md y el CLAUDE.md de ede-compositor. Después las secciones 8, 9 y 17 de docs/08-compositor.md.

Estado (2026-12-17):
- Fases 8.1.0 a 8.1.6 fusionadas en main (ede-compositor, ede, ede-core, ede-dialog) y subidas a origin. 8.1.0 a 8.1.5 están aceptadas en la pantalla real de la VM ede-sid. 8.1.6 (portapapeles, selección primaria, viewporter, cursor-shape, xdg-activation, escala fraccionaria con marcos, idle-notify, idle-inhibit, output-power, session-lock) se fusionó SIN probar en pantalla real, salvo el portapapeles (foot <-> FLTK, bien). Lo pendiente de probar, con comandos exactos, está en la sección Tests de ede-compositor/CLAUDE.md y en docs/STATUS.md, "Next, in order", punto 4.
- Dos ramas de ede-compositor NO están en main y fusionan limpio: claude/layer-invalid-size (arreglo del panel alto como la pantalla tras cambiar de consola; pasó en pantalla real pero nunca se fusionó: sin ella el fallo puede volver) y claude/8.1.4-debug (opcional). Dímelo al empezar y te doy el comando de fusión; no las fusiones tú.
- ede-dialog: arreglado el cierre con SIGSEGV (ventana 0x0). Falta instalarlo en ~/ede-work/install y comprobar en la VM que, al lanzar desde el menú algo sin ejecutable, sale el aviso.

Qué quiero ahora:
1. Pregúntame primero qué resultados tengo de la lista de 8.1.6 y arregla en claude/<tema> lo que falle (si algo falla, va antes que 8.1.7).
2. 8.1.7: propón el orden de subfases y empieza. Criterio (sección 8 de 08-compositor.md): uso diario sin labwc, "ede-session" y edelib::CompositorSession, y el .deb (tools/make-deb.sh, depende de polkitd, FLTK parcheada en /opt/ede/lib). Revisa también la sección 9 (qué cambia al dejar labwc: labwc-tweaks deja de valer, hacen falta diálogos propios para ratón, touchpad, cursor, tema y atajos).
3. Pendientes que arrastrar: teclado del sistema (06, punto 17: sembrar keyboard.layout desde localectl y que el applet siga lo que usa el compositor), popups del panel relativos al borde, iconos del escritorio que se solapan, atajo para bloquear (ede-screen-lock hoy usa swaylock; ya habla ext-session-lock) y reposo con output-power en lugar de wlopm.

Decisiones mías que no debes reabrir:
- NO cambies los atajos por defecto de defaults.sql (Ctrl+Alt+Backspace, Ctrl+Alt+Fn, Ctrl+Alt+Izq/Der, Ctrl+Alt+1..4): chocan con el host, me apaño con el teclado virtual de VirtualBox.
- El limitador de tamaño al redimensionar (claude/resize-throttle) está descartado para siempre.
- Botón central y Ctrl+V son selecciones distintas (primaria y portapapeles), como en cualquier Wayland; FLTK no tiene selección primaria en Wayland y no se va a tocar.

Cosas aprendidas:
- La ruta de la base de datos se compila dentro de libedelib a partir de CMAKE_INSTALL_PREFIX (ede-core/CMakeLists.txt): instala ede-core configurando con -DCMAKE_INSTALL_PREFIX=$HOME/ede-work/install; "cmake --install --prefix" NO basta y el panel arranca sin applets.
- Lanzar en pantalla real: "sudo chvt 1; pkill -TERM ede-compositor", vaciar ~/compositor.log y el comando de lanzamiento de ede-compositor/CLAUDE.md. El log tiene bytes binarios: usa grep -a.
- Con "exec foot" y systemd-run el directorio de trabajo es ede-compositor: si una aplicación se cierra con SIGSEGV aparece un core.* allí.
- El test headless 'session' (tests/session.sh + tests/session_client.c) es la base para probar protocolos nuevos; un cliente FLTK se puede escribir en 10 líneas con fltk-config para reproducir problemas de aplicaciones reales.

Cómo trabajar: decide tú lo técnico y documéntalo (sección 18 de 08-compositor.md para 8.1.7); pregúntame solo cambios del plan, cosas irreversibles o pasos manuales. Rama nueva claude/<tema> desde main en cada repo que toques; nunca empujes a main: yo pruebo en la VM y fusiono con --ff-only. Commits con mi identidad (Jose Reina Leon) y tests (ctest, ASan/UBSan, clang-tidy, -fanalyzer) pasando antes de decir que algo está hecho. Conversación en español; todo lo que va a GitHub, en inglés.
```
