# ede (meta)

Repositorio central de EDE Desktop 3.0: documentos generales (`docs/`), scripts para compilar todo (`tools/build-all.sh`, `tools/repos.txt`) y empaquetar (`tools/make-deb.sh`), el flujo de CI reutilizable de los componentes (`.github/workflows/component.yml`) y el manual general (`doc/`).

Cada componente es un repositorio propio con su `CLAUDE.md`. Al empezar una sesión: `docs/00-directrices.md`, `docs/01-repositorios.md` (punto de retomada) y el `CLAUDE.md` del repo en el que se trabaja.

Documentos:
- `docs/00-directrices.md`: normas comunes.
- `docs/01-repositorios.md`: lista de repos, dependencias, acoplamientos que quedan, CI, punto de retomada.
- `docs/03-orden-pruebas.md`: orden de las pruebas en la VM (los casos están en cada `CLAUDE.md`).
- En el proyecto de claude.ai también están el catálogo de aplicaciones (02) y la verificación de los parches de FLTK (04).

Pendiente tras la división:
- `tools/make-deb.sh`: montar el paquete compilando los repos (como `build-all.sh`) en un prefijo privado en lugar del árbol único.
- Retirar `tools/build-ede.sh` (sustituido por `build-all.sh`; hoy solo da la lista de dependencias).
