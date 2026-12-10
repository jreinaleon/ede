# EDE Desktop 3.0 — Orden de pruebas en la VM

Los casos de cada componente están en su `CLAUDE.md` («Pruebas en la VM»; ✅ probado · 🔶 sin confirmar · ⬜ sin probar · ❌ falla). Aquí solo el orden, de más a menos importante para un escritorio usable a diario (decisión de Jose, 2026-12-09). Lo que falle se arregla en la nube en su repo, se recompila (`tools/build-all.sh --only <repo>`) y se vuelve a probar.

0. **Antes de seguir:** confirmar la anchura de los botones de la barra de tareas (`ede-applet-taskbar`) y lo pendiente de la verificación de FLTK (`04-verificacion-parches-fltk.md`, «Pendiente en la VM»: `ede-panel`, `ede-applet-start-menu`, `ede-applet-volume`).
1. **Create launcher** (`ede-desktop`), con los retoques que pida Jose.
2. **Lanzar programas:** entradas del menú (`ede-applet-start-menu`), Run Program… (`ede-launch`), aplicaciones preferidas (`ede-preferred-applications`); qué navegador abre la ayuda (`ede-help`).
3. **Seguridad:** bloqueo e inactividad (`ede-screen-lock`, `ede-screensaver-conf`).
4. **Teclado y red:** `ede-keyboard-conf` y la bandera; teclado español en todas las ventanas y en el bloqueo (`ede-session`); bandeja con `nm-applet --indicator` (`ede-applet-system-tray`).
5. **Sesión robusta:** autostart y cambio de resolución (`ede-session`, `ede-autostart`), varias notificaciones (`ede-notify-daemon`).
6. **Hora y aspecto:** `ede-timedate` (polkit), `ede-appearance`, `ede-desktop-conf`.
7. **Detalles del panel y del escritorio:** menú del botón de la barra de tareas, otro escritorio, XWayland; Hider; carpetas, ordenar, renombrar y borrar iconos; batería oculta.
8. **Aplicaciones:** calculadora, visor de imágenes, ayuda, consejos, About, ede-dialog, informes de fallos.
9. **Paquete:** `tools/make-deb.sh` y su instalación en una VM Debian 13 limpia.
