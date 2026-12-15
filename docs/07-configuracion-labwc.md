# EDE Desktop 3.0 — Configuración de labwc

Dónde está la configuración del compositor, qué cambia la herramienta oficial de labwc y qué le queda a EDE, para no duplicar trabajo. Revisado el 2026-12-15 con labwc 0.8.3 y labwc-tweaks 0.2.0.

## 1. Dónde se configura

| Qué | Dónde | Quién lo escribe |
|---|---|---|
| Configuración de EDE (escritorios, atajos, reglas de ventana, colocación, tema) | `ede-session`: `rc.xml`, `menu.xml`, `autostart.in` → `PREFIX/etc/xdg/labwc/` | el paquete (no se toca a mano) |
| Tema de las decoraciones de EDE | `ede-session`: `themerc` → `PREFIX/share/themes/EDE/labwc/` | el paquete |
| Ajustes del usuario | `~/.config/labwc/rc.xml` | labwc-tweaks, o a mano |
| Variables del usuario (teclado, cursor) | `~/.config/labwc/environment` | labwc-tweaks y `ede-keyboard-conf` (`edelib/LabwcSession.h`) |
| Entorno de la sesión (PATH, XDG_*, teclado de `/etc/default/keyboard` si no hay otro) | `ede-session`: `startede-labwc` | el paquete |
| Colores, estilo y letra de FLTK, tema de iconos | `~/.config/ede/ede-settings.conf` | `ede-appearance` (no es de labwc) |

- labwc busca primero en `~/.config/labwc` y después en `XDG_CONFIG_DIRS` (EDE añade `PREFIX/etc/xdg`). **Por defecto lee solo el primer `rc.xml` que encuentra.** `startede-labwc` lo arranca con **`--merge-config`** (desde 2026-12-15): lee la del sistema y después la del usuario, y ganan los valores del usuario. Sin esa opción, cualquier `~/.config/labwc/rc.xml` —también el que crea labwc-tweaks la primera vez, que solo lleva `<core></core>`— anulaba toda la configuración de EDE.
- Colocación de ventanas nuevas: `cascade` (la primera centrada, las siguientes desplazadas). Con `automatic` (mínimo solapamiento) los cuadros salían arriba a la izquierda con el escritorio vacío. En labwc 0.8.3 no hay forma de centrar solo los cuadros.

## 2. labwc-tweaks

Herramienta gráfica oficial de configuración de labwc (Qt6, libxml2, glib2). Escribe solo en `~/.config/labwc/rc.xml` y `~/.config/labwc/environment` (o en `LABWC_CONFIG_DIR`); si no existe `rc.xml`, crea uno casi vacío. Ajustes que gestiona (lista sacada del código, `src/`):

- **Apariencia (tema de labwc):** nombre del tema, radio de las esquinas, sombras, botones y diseño de la barra de título, mostrar el título, decoración de las ventanas maximizadas, mantener el borde, icono de reserva de las aplicaciones, iconos en los menús.
- **Comportamiento:** política de colocación, foco (seguir al ratón, elevar al enfocar y su retardo), ajuste a bordes y esquinas, resistencia, redimensionado (zona de esquinas, contenido, área mínima), selección primaria, decoración por defecto, separación (gap), lupa, escritorios.
- **Ratón y táctil:** libinput por dispositivo (velocidad, aceleración, desplazamiento natural, tocar para pulsar, zurdo, desactivar al escribir…).
- **Teclado:** repetición, bloq. núm., ámbito de la distribución, y distribución, variante y opciones con `XKB_DEFAULT_*` en `environment`.
- **Cursor:** `XCURSOR_THEME` y `XCURSOR_SIZE` en `environment`.
- **Atajos de teclado** (editor de `keybind`).
- **Salida:** sincronización adaptativa, tearing, activar salidas al conectarlas, reutilizar el modo, Xwayland persistente.

Paquete en Debian 13: **sin comprobar** (packages.debian.org no respondió). Si no está, habría que empaquetarlo o compilarlo.

## 3. Qué hace EDE y qué no duplicar

- **No duplicar en EDE** lo que ya hace labwc-tweaks: tema de las decoraciones, comportamiento de ventanas, ratón y táctil, repetición de teclado, cursor y atajos. Para eso, EDE puede lanzar labwc-tweaks desde `ede-conf` (su `.desktop`) en lugar de escribir cuadros propios.
- **Compatibles ya:** `ede-keyboard-conf` escribe `XKB_DEFAULT_LAYOUT` en el mismo `environment` que labwc-tweaks y pide a labwc que recargue; los dos se pueden usar.
- **Solo de EDE** (labwc-tweaks no lo toca): colores, estilo y letra de los programas FLTK y tema de iconos (`ede-appearance`), fondo e iconos del escritorio (`ede-desktop-conf`), panel y applets, salvapantallas y bloqueo, hora, aplicaciones preferidas.
- **Por decidir (Jose):** si el tema de labwc (decoraciones) se elige con labwc-tweaks o se integra en `ede-appearance` para cambiar a la vez colores de FLTK y decoraciones; incluir labwc-tweaks en el paquete o en `ede-conf`; revisar otras herramientas del proyecto labwc (generador de menús, conversor de temas GTK) antes de escribir equivalentes.
