# EDE Desktop 3.0 — Estado y punto de retomada

Se actualiza al final de cada sesión: repo, rama, último commit y siguiente paso. Lo de cada componente está en su `CLAUDE.md`.

## PUNTO DE RETOMADA (2026-12-11 08:30)

- **División hecha y comprobada:** los 36 repos están en GitHub, públicos y con `main`, y **la CI de los 36 está en verde** (cada componente compila solo en Debian 13 limpio). `edelib` se llama ahora `ede-core`; `ede` es el meta-repo. Las ramas antiguas (`cmake`, `master`, `claude/*`) siguen en `ede-core` y `ede`. Nuevos: `efiler` y `ede-themes` (código original con su historial, de `edeproject/svn`; sin `CLAUDE.md`, CI ni línea en `tools/repos.txt` todavía).
- **Documentación movida a GitHub** (2026-12-11): los documentos generales están en `ede/docs/` (este, `00`–`04`); el proyecto de claude.ai solo conserva un documento que apunta aquí.
- **En curso:** paso 1. Jose lanzó en la VM `build-all.sh --deps --tests --prefix ~/ede-work/install`, con los repos en `~/ede-work/repos/` y la instalación antigua apartada en `~/ede-work/install.old-20261211`. Log: `~/build-all.log`.
- **Siguiente, por orden:**
  1. **Pasar la VM a los repos nuevos:** comprobar que `build-all.sh` termina con `EXIT=0`, relanzar la sesión (`sudo systemctl restart getty@tty1`) y comprobar que todo sigue igual.
  2. **Terminar de probar los parches de FLTK en la VM** (labwc 0.8.3): el programa de prueba `test/wayland_layer_shell.cxx` de la rama `wayland-layer-shell` del fork (sus 10 comprobaciones), y lo pendiente de `04-verificacion-parches-fltk.md`: Super y Escape después de que otra ventana se lleve el foco, ventana del volumen a escala 1,5 y Hider a escala 1,5.
  3. **Escritorio funcional** (`03-orden-pruebas.md`): anchura de los botones de la barra de tareas; lanzar programas; bloqueo e inactividad (que `swaylock` no salga en blanco: fondo de EDE o color oscuro con indicador); teclado y red; agente polkit.
  4. **Paquete:** adaptar `tools/make-deb.sh` a los repos (y retirar `build-ede.sh`); primer `.deb` en una VM limpia.
- **Después:** Create launcher, `efiler`, `ede-themes` y el resto del catálogo (`02-catalogo-aplicaciones.md`).
- **FLTK:** 0001/0002 + programa de prueba (a014068) en revisión en fltk.coredev (Albrecht; revisará Manolo; mensajes de Jose moderados); 0003 y 0004 por proponer. Subir `FLTK_TAG` de 1.4.3 a 1.4.5 queda como pendiente pequeño.
- **Otros pendientes:** reescribir `ede-about` y decidir qué hacer con las referencias a equinox-project.org y los nombres D-Bus `org.equinoxproject.*` (proponer la bifurcación a los autores originales o cambiar los enlaces); revisar los ~26 commits de `edeproject/ede` desde 2016.
