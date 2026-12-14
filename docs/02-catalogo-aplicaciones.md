# EDE Desktop 3.0 — Catálogo de aplicaciones (KDE / GNOME → EDE)

Planificación del 2026-12-08 (actualizada el 2026-12-11). Objetivo: un escritorio **completo**, sin perder la filosofía minimalista de EDE. Muchas aplicaciones serán **frontends FLTK de herramientas de línea de comandos o servicios D-Bus que ya existen**, en lugar de reimplementar su lógica.

## Criterios

- **Prioridad**: P1 = sin ella el escritorio no se puede usar a diario; P2 = la echa de menos casi cualquier usuario; P3 = completa el escritorio; P4 = opcional o de nicho.
- **Tipo**:
  - **Nativa**: lógica propia en C++23/FLTK, con edelib.
  - **Frontend**: interfaz FLTK sobre una herramienta existente. Se llama a la herramienta con `Run`/`ede-launch`, o se usa su API D-Bus con Edbus. Siempre se prefiere D-Bus o una salida pensada para máquinas (`--json`, `-t`, IPC) a analizar texto.
  - **Externa**: se usa la aplicación de otro proyecto y EDE solo la configura como preferida (`ede-preferred-applications`).
- **Esfuerzo**: S (días), M (1–3 semanas), L (más de un mes).
- **Wayland**: todo debe funcionar en la sesión labwc; X11 puro solo como compatibilidad.
- Nombre provisional de los programas: `ede-<función>` (salvo los que recuperan un nombre histórico de EDE, como `efiler`).

## P1 — Imprescindibles

| # | Función | KDE | GNOME | EDE hoy | Propuesta EDE | Tipo / backend | Esf. |
|---|---|---|---|---|---|---|---|
| 1 | Agente de autenticación polkit | polkit-kde-agent | (integrado en gnome-shell) | — (ede-timedate y apagado lo necesitan) | `ede-polkit-agent` | Nativa sobre `polkit-agent-1` (libpolkit-agent) | M |
| 2 | Gestor de archivos | Dolphin | Files (Nautilus) | — | **`efiler`** (decisión de Jose, 2026-12-11): partir del efiler original de EDE (ver «Código recuperable del EDE original»); panel lateral, iconos/lista, copiar/mover con progreso, papelera XDG, abrir con (MimeType de edelib) | Nativa; montaje con udisks2 (D-Bus) | L (menos partiendo del original) |
| 3 | Montaje de dispositivos extraíbles | (Dolphin + Solid) | (Files + gvfs) | emountd retirado (7.3) | Servicio + applet de aviso y expulsión | Frontend D-Bus de **udisks2** | M |
| 4 | Editor de texto | Kate / KWrite | Text Editor | — | `ede-edit` con Fl_Text_Editor: pestañas, buscar/reemplazar, resaltado básico | Nativa | M |
| 5 | Terminal | Konsole | Console / Ptyxis | xterm/uxterm externo | Usar **foot** (Wayland) como terminal preferido por defecto; terminal propio solo si se decide más tarde | Externa | S |
| 6 | Red (Wi-Fi, cable, VPN) | Plasma NM | Ajustes → Red | — (bandeja SNI admite `nm-applet --indicator`) | Applet de red + diálogo de conexiones | Frontend D-Bus de **NetworkManager** (`nmcli` como plan B) | M |
| 7 | Mezclador de audio | Plasma PA | Ajustes → Sonido | applet de volumen con deslizador emergente (wpctl/pactl); mezclador provisional pavucontrol | `ede-mixer`: salidas/entradas, volumen por aplicación | Frontend de `wpctl`/`pactl` (más adelante la API de PipeWire) | M |
| 8 | Pantallas (resolución, posición, escala) | KScreen | Ajustes → Pantallas | — | `ede-display-conf` | Frontend de **wlr-randr**; guardar con **kanshi** | M |
| 9 | Capturas de pantalla | Spectacle | Screenshot (integrado) | — | `ede-screenshot`: pantalla, ventana, región, retardo, copiar/guardar | Frontend de **grim + slurp** (+ `wl-copy`) | S |
| 10 | Energía, inactividad y brillo | PowerDevil | Ajustes → Energía | ede-screensaver-conf (inactividad con swayidle) | Completar con brillo | Frontend de **swayidle/swaylock** y **brightnessctl** | S |
| 11 | Monitor del sistema | System Monitor | System Monitor | applets de CPU y memoria | `ede-sysmon`: procesos (terminar, prioridad), CPU, memoria, red, discos | Nativa sobre `/proc` | M |
| 12 | Visor de PDF y documentos | Okular | Papers / Document Viewer | — | `ede-docview` | Nativa sobre **libmupdf** o **poppler-cpp** (por decidir) | M |

## P2 — Muy recomendables

| # | Función | KDE | GNOME | EDE hoy | Propuesta EDE | Tipo / backend | Esf. |
|---|---|---|---|---|---|---|---|
| 13 | Gestor de archivadores | Ark | File Roller | — | `ede-archive`: ver, extraer, crear | Frontend de **bsdtar** (libarchive) y `7z` | S |
| 14 | Reproductor de vídeo | Dragon / Haruna | Showtime / Videos | — | `ede-player` (vídeo y audio sueltos) | Frontend de **mpv** por su IPC JSON | M |
| 15 | Reproductor de música | Elisa | Music / Decibels | — | `ede-music`: biblioteca y listas | Frontend de **mpd** (`mpc` o protocolo directo) | M |
| 16 | Portapapeles con historial | Klipper | (extensión) | — | Applet de portapapeles | Frontend de **wl-clipboard + cliphist** | S |
| 17 | Bluetooth | Bluedevil | Ajustes → Bluetooth | — | Applet + diálogo de emparejado | Frontend D-Bus de **BlueZ** (`bluetoothctl` como plan B) | M |
| 18 | Impresoras | Printer Manager | Ajustes → Impresoras | — | `ede-printers` | Frontend de **CUPS** (`lpstat`, `lpadmin`, o la API de libcups) | M |
| 19 | Editor del menú | KMenuEdit | Alacarte / Menu Main | — | `ede-menu-edit` | Nativa sobre XdgMenuReader y DesktopFile (edelib) | S |
| 20 | Actualizaciones y software | Discover | Software | — | `ede-updates`: avisar y aplicar actualizaciones; instalar paquetes | Frontend de **PackageKit** (D-Bus/`pkcon`) o `apt` | M |
| 21 | Uso de disco | Filelight | Disk Usage Analyzer | — | `ede-diskusage` | Nativa (recorrido propio) o `du` | S |
| 22 | Búsqueda de archivos | KFind | (Files / Tracker) | — | `ede-find` | Frontend de **plocate** y `find` | S |
| 23 | Apariencia | Ajustes → Apariencia | Tweaks | `ede-appearance` (colores, estilo, letra, iconos) | Ampliar: cursor y **tema de labwc** (elegir entre los temas de `ede-themes`) | Nativa + `themerc` de labwc | M |
| 24 | Ratón y panel táctil | Ajustes → Ratón | Ajustes → Ratón | — | Integrar en ede-conf | Escribe `rc.xml` de labwc (libinput) y recarga | S |
| 25 | Visor de registros | KSystemLog | Logs | — | `ede-logs` | Frontend de **journalctl** `-o json` | S |
| 26 | Calendario | KOrganizer / popup del reloj | Calendar | applet de reloj | Calendario emergente en el reloj (como el deslizador del volumen); agenda más adelante | Nativa (Fl_Calendar de edelib si existe) | S |

## P3 — Completan el escritorio

| # | Función | KDE | GNOME | Propuesta EDE | Tipo / backend | Esf. |
|---|---|---|---|---|---|---|
| 27 | Información del sistema | Info Center | Ajustes → Acerca de | ampliar `ede-about` o `ede-sysinfo` | Frontend de `lscpu`, `lsblk`, `lspci`, `/etc/os-release` | S |
| 28 | Discos y particiones | Partition Manager | Disks | `ede-disks`: SMART, formatear, montar | Frontend D-Bus de **udisks2** | L |
| 29 | Gestor de contraseñas y llavero | KWalletManager | Passwords and Keys (Seahorse) | Usar **gnome-keyring** como Secret Service; visor sencillo | Externa / frontend de Secret Service | S |
| 30 | Usuarios | Ajustes → Usuarios | Ajustes → Usuarios | `ede-users` | Frontend D-Bus de **accountsservice** | M |
| 31 | Mapa de caracteres y emoji | KCharSelect | Characters | `ede-charmap` | Nativa (FLTK + fontconfig) | S |
| 32 | Visor de fuentes | Font Viewer (KFontView) | Fonts | `ede-fonts` | Nativa (fontconfig) | S |
| 33 | Grabador de pantalla | Spectacle (vídeo) | (integrado) | Opción de `ede-screenshot` | Frontend de **wf-recorder** | S |
| 34 | Selector de color | KColorChooser | (extensiones) | `ede-colorpicker` | grim + lectura del píxel | S |
| 35 | Notas | KNotes | (Notes) | `ede-notes` | Nativa | S |
| 36 | Relojes, alarmas y temporizadores | KClock | Clocks | Funciones del applet de reloj | Nativa + notificaciones | S |
| 37 | Escáner | Skanlite | Document Scanner | `ede-scan` | Frontend de **scanimage** (SANE) | S |
| 38 | Escritorio remoto | KRDC | Connections | `ede-remote` | Frontend de **xfreerdp** / **wlvncc** | S |
| 39 | Comparar archivos | Kompare | Meld (externo) | `ede-diff` | Frontend de `diff -u` | S |
| 40 | Tiempo meteorológico | KWeather | Weather | applet | Frontend de un servicio web (p. ej. wttr.in con `curl`) | S |
| 41 | Cámara web | Kamoso | Camera (Snapshot) | `ede-camera` | Frontend de **ffmpeg** / v4l2 | M |
| 49 | Temas del escritorio | (temas globales) | (temas) | — (repartido: iconos en `ede-data`, tema «EDE» de labwc en `ede-session`, colores en `ede-settings.conf`) | **`ede-themes`** (decisión de Jose, 2026-12-11): los 19 temas de decoración de ventanas de EDE 1.x convertidos a temas de labwc; más adelante, reunir aquí los temas que hoy están repartidos | Datos (temas de labwc: `themerc` + botones XPM/PNG) | S–M |

## P4 — Opcionales o de nicho

| # | Función | KDE | GNOME | Propuesta |
|---|---|---|---|---|
| 42 | Grabación de discos | K3b | Brasero | Frontend de `xorriso` (solo si se pide) |
| 43 | Torrents | KTorrent | (Transmission) | Externa: Transmission |
| 44 | Cortafuegos | Ajustes → Cortafuegos | (Gufw) | Frontend de `ufw` |
| 45 | Editor hexadecimal | Okteta | (GHex) | Nativa |
| 46 | Diccionario | (KDE dict) | Dictionary | Frontend de `dict` |
| 47 | Lupa y accesibilidad | KMag, Orca | Magnifier, Orca | Investigar con labwc |
| 48 | Juegos sencillos | KPatience, KMines… | Mines, Sudoku… | Fuera del alcance |

## Código recuperable del EDE original

El historial completo de EDE antes de git está en **`github.com/edeproject/svn`** («Copy of old EDE subversion repository with full history. Obsolete.»): 9390 commits de septiembre de 2002 a junio de 2016 (Sanel Zukan, Mikko Lahteenmaki, Alexey Parshin, Vedran Ljubovic, Dejan Lekic y otros). Carpetas: `ede`, `edelib` (con trunk, ramas y etiquetas), `ede-1.x`, `themes-1.x`, `efltk`, `efiler`, `jam`, `attic` (gestor de ventanas, escritorio y servicios abandonados), `www`, `art`; 36 ramas.

- **`efiler`** → base del gestor de archivos `efiler` (n.º 2), repo `jreinaleon/efiler` (creado el 2026-12-11 con su historial). Unas 250 KB de C++ (Vedran Ljubovic, 2006–2008; casi sin cambios desde 2009): `EDE_FileIconView`, `EDE_FileDetailsView`, `EDE_DirTree`, `EDE_Browser`, `OpenWith`, `Properties`, `fileops`, `filesystem`, `mailcap`. Está hecho sobre **FLTK 1.x y edelib**; hay que quitar lo de X11 (`X11/xpm.h`, `FL/x.H` para el icono) y adaptar lo que use partes de edelib ya retiradas. Se conservan los copyright originales.
- **`themes-1.x`** → base de `ede-themes` (n.º 49), repo `jreinaleon/ede-themes` (creado el 2026-12-11 con su historial). 19 temas de decoración de ventanas (barra de título y botones con XPM y un `.theme`): EdeAirlock, EdeBox, EdeDetroit, EdeOpus3, EdeOpusBlue, EdeSmoke, WrongCrack, brux, classic, classic2, eflat, eflat-dark, google, microGUI, oOX, stx, xp, entre otros. labwc acepta botones XPM/PNG en sus temas, así que se pueden convertir. Elegibles desde `ede-appearance` (n.º 23).
- **`ede-1.x`** (EDE 1.2 sobre eFLTK) → modelo de interfaz para reescribir utilidades y cuadros de configuración (editor del menú, búsqueda de archivos, pantalla, mezclador, atajos…); el código no se porta tal cual porque eFLTK deriva de FLTK 2. Se compila y se prueba en una VM de referencia: ver `05-vms-referencia.md`.

## Externas (no se reimplementan)

Navegador, correo (Thunderbird), ofimática (LibreOffice), edición de imágenes (GIMP/Krita), mensajería y similares. EDE los integra como aplicaciones preferidas y con entradas de menú correctas.

**Navegador (decisión 2026-12-09):**
- Navegador web por defecto: **Firefox ESR** (en Debian el ejecutable es `firefox-esr`), o el que apunte `x-www-browser`. Chromium como alternativa.
- **Dillo** (navegador FLTK sin JavaScript; 3.3.0 de abril de 2026, primera con FLTK 1.4) como visor recomendado para la **ayuda de EDE**, que es HTML estático. No sirve para webs modernas: no tiene JavaScript, y sus plugins (procesos externos por stdin/stdout) no pueden añadirlo.
- Firefox no se puede usar como motor dentro de una interfaz FLTK: Gecko no se puede incrustar en escritorio (XULRunner abandonado; GeckoView solo Android).
- Pendiente en `ede-preferred-applications`: actualizar las listas (anticuadas: Midori, Seamonkey, `firefox` en vez de `firefox-esr`) y mostrar solo los programas instalados.

## Muy largo plazo

- **Navegador propio de EDE** (`ede-browser`): interfaz FLTK sobre **WPE WebKit** (WebKit sin toolkit, pensado para Wayland); Servo como alternativa a vigilar. Decisión de Jose (2026-12-09): **solo a muy largo plazo**, cuando el escritorio esté completo.

## Infraestructura que exigen estas aplicaciones

- **xdg-desktop-portal** con backend `-wlr` (capturas, compartir pantalla) y, a largo plazo, un backend propio para el selector de archivos.
- **Diálogo de archivos de edelib** común para todas las aplicaciones (vista de lista, lugares, vista previa); hoy se usa el de FLTK. Las vistas de `efiler` pueden servir también aquí.
- **Asociaciones MIME y "Abrir con"** (MimeType/DesktopFile de edelib) compartidas por el gestor de archivos, el escritorio y los visores.
- **Notificaciones** (ya existen) para descargas, montajes, capturas y actualizaciones.
- **ede-conf** como centro de configuración que agrupe 6–10, 17, 18, 23, 24 y 30.
- Cada programa con ventana tiene su `.desktop` con el mismo nombre que su app_id (la barra de tareas saca de ahí el icono).

## Orden propuesto de implementación

1. **1 polkit agent**: lo necesitan servicios que ya existen.
2. **5 terminal** (foot como preferido) y **9 capturas**: muy útiles con muy poco esfuerzo.
3. **4 editor de texto** y **13 archivadores**: necesarios para el día a día y prueban el diálogo de archivos de edelib.
4. **3 montaje (udisks2)** y **2 gestor de archivos `efiler`**, partiendo del efiler original: primero portarlo tal cual (compilar, quitar X11, navegar, copiar, papelera, abrir con) y luego ampliarlo.
5. **6 red**, **7 mezclador**, **10 energía/brillo** y **8 pantallas**, integrados en ede-conf.
6. **11 monitor del sistema**, **12 visor de PDF**, **14 vídeo** y **15 música**.
7. El resto de P2 y después P3 (incluido **49 `ede-themes`**), según lo que se eche de menos en el uso real.

## Encaje en los repositorios

- **Un repositorio por componente nuevo** (decisión 2026-12-10): `efiler`, `ede-themes`, `ede-polkit-agent`, `ede-applet-<nombre>` para applets nuevos, etc. Cada uno con su `CLAUDE.md` (plantilla en cualquier repo existente), la CI reutilizable del repo `ede` y su línea en `tools/repos.txt` y `docs/01-repositorios.md`.
- Si solo necesita una ventana FLTK, sin edelib (como ede-calc), para que sirva en cualquier escritorio.
