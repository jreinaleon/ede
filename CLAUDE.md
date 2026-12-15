# ede (meta)

Repositorio central de EDE Desktop 3.0: documentos generales (`docs/`), scripts para compilar todo (`tools/build-all.sh`, `tools/repos.txt`), el entorno de pruebas en la nube (`tools/cloud/`: labwc headless y ratón y teclado virtuales; ver `docs/00-directrices.md`, sección 8) y empaquetar (`tools/make-deb.sh`), el flujo de CI reutilizable de los componentes (`.github/workflows/component.yml`) y el manual general (`doc/`).

Cada componente es un repositorio propio con su `CLAUDE.md`. Al empezar una sesión: `docs/00-directrices.md`, `docs/STATUS.md` (punto de retomada), `docs/01-repositorios.md` y el `CLAUDE.md` del repo en el que se trabaja. Toda la documentación del proyecto vive aquí (decisión de Jose, 2026-12-11); el proyecto de claude.ai solo apunta a este repo.

Documentos:
- `docs/00-directrices.md`: normas comunes.
- `docs/STATUS.md`: estado y punto de retomada.
- `docs/01-repositorios.md`: lista de repos, dependencias, acoplamientos que quedan, CI.
- `docs/02-catalogo-aplicaciones.md`: aplicaciones previstas (KDE/GNOME → EDE), prioridades y código recuperable del EDE original.
- `docs/03-orden-pruebas.md`: orden de las pruebas en la VM (los casos están en cada `CLAUDE.md`).
- `docs/04-verificacion-parches-fltk.md`: verificación de los parches Wayland de FLTK y lo pendiente en la VM.
- `docs/05-vms-referencia.md`: VM de referencia con EDE 1.2 y EDE 2.1 originales (X11), cómo se compilan (`tools/legacy/`) y qué se puede reutilizar.
- `docs/06-problemas-vm.md`: problemas encontrados por Jose en la VM, por componente, con su causa probable y su estado.
- `docs/07-configuracion-labwc.md`: dónde se configura labwc, qué cambia labwc-tweaks y qué no debe duplicar EDE.
- `docs/08-compositor.md`: plan del compositor propio sobre wlroots (punto 8.1), protocolos, fases y decisiones pendientes.

Pendiente tras la división:
- `tools/make-deb.sh`: montar el paquete compilando los repos (como `build-all.sh`) en un prefijo privado en lugar del árbol único. Incluye la FLTK parcheada de `ede-fltk`, compilada al generar el paquete, en `/opt/ede/lib` con RPATH (decisión 2026-12-11; ver `docs/STATUS.md`).
- Retirar `tools/build-ede.sh` (sustituido por `build-all.sh`; hoy solo da la lista de dependencias).
