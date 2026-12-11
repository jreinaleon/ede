# EDE Desktop 3.0 — Estado y punto de retomada

Se actualiza al final de cada sesión: repo, rama, último commit y siguiente paso. Lo de cada componente está en su `CLAUDE.md`.

## PUNTO DE RETOMADA (2026-12-11 16:15)

- **División hecha y comprobada:** los 36 repos están en GitHub, públicos y con `main`, y **la CI de los 36 está en verde** (cada componente compila solo en Debian 13 limpio). `edelib` se llama ahora `ede-core`; `ede` es el meta-repo. Las ramas antiguas (`cmake`, `master`, `claude/*`) siguen en `ede-core` y `ede`. Nuevos: `efiler` y `ede-themes` (código original con su historial, de `edeproject/svn`; sin `CLAUDE.md`, CI ni línea en `tools/repos.txt` todavía).
- **Documentación movida a GitHub** (2026-12-11): los documentos generales están en `ede/docs/` (este, `00`–`05`); el proyecto de claude.ai solo conserva un documento que apunta aquí.
- **Hecho hoy:** 1) la VM compila desde los repos (`build-all.sh --deps --tests`, EXIT=0; repos en `~/ede-work/repos/`, instalación antigua en `~/ede-work/install.old-20261211`) y la sesión arranca igual que antes. 2) Programa de prueba de FLTK probado en la VM: bien salvo el menú del fondo (ver doc 04).
- **Siguiente, por orden:**
  1. ✅ **Menú de capa que se abría en la posición anterior: arreglado y probado en la VM** (programa de prueba y EDE). Causa: `pointer_button()` no recalculaba las coordenadas y, tras un `popup_done` de labwc 0.8, se quedaba con las del clic que abrió el menú. Commit `c4f3e05` en la rama `wayland-layer-shell` del fork y parche **0005** en `ede-fltk` (fusionado en `main`). Avisado en fltk.coredev (respuesta en el hilo del RFC, 16:12; los mensajes de Jose pasan por moderación: no enviar dos veces).
  2. **SIGUIENTE — Super abre el menú de inicio con cualquier foco**, como en Cinnamon (doc 04, «Pendiente en la VM» 1): atajo de labwc en `ede-session` + aviso al panel.
  3. **Emergentes del panel respecto al borde del panel** (deslizador del volumen, menú de inicio…): función común en el SDK de `ede-panel`.
  4. **Escritorio funcional** (`03-orden-pruebas.md`): anchura de los botones de la barra de tareas; lanzar programas; bloqueo e inactividad (que `swaylock` no salga en blanco: fondo de EDE o color oscuro con indicador); teclado y red; agente polkit.
  5. **Paquete:** adaptar `tools/make-deb.sh` a los repos (y retirar `build-ede.sh`); primer `.deb` en una VM limpia. **Decisión (2026-12-11):** hasta que Debian traiga una FLTK con nuestros parches (1.5, Debian 14 o backports), el paquete lleva su propia FLTK parcheada, compilada al generar el paquete (nunca al instalar) e instalada en `/opt/ede/lib` con RPATH, sin chocar con el `libfltk1.4` del sistema; cuando FLTK acepte los parches, pasar a una instantánea de `master`/1.5 con menos parches, aún privada; cuando llegue a Debian, depender de la del sistema y retirar `ede-fltk`. Más adelante, cuando haya usuarios: repositorio apt propio firmado.
- **VM de referencia (EDE original, X11):** EDE 1.2 funciona en la VM `debian-ede` (puerto 2223) con `tools/legacy/build-ede1.sh` (2026-12-14); falta EDE 2.1 y revisar los cuadros de EDE 1 para el catálogo. Ver `05-vms-referencia.md`.
- **Después:** Create launcher, `efiler`, `ede-themes` y el resto del catálogo (`02-catalogo-aplicaciones.md`).
- **FLTK:** 0001/0002 + programa de prueba (a014068) en revisión en fltk.coredev (Albrecht; revisará Manolo; mensajes de Jose moderados); 0003 y 0004 por proponer. Subir `FLTK_TAG` de 1.4.3 a 1.4.5 queda como pendiente pequeño.
- **Otros pendientes:** reescribir `ede-about` y decidir qué hacer con las referencias a equinox-project.org y los nombres D-Bus `org.equinoxproject.*` (proponer la bifurcación a los autores originales o cambiar los enlaces); revisar los ~26 commits de `edeproject/ede` desde 2016.
