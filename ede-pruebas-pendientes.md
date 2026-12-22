# EDE 3.0: pruebas pendientes (a 21-12-2026)

[VM] = ya comprobado sin pantalla, falta que lo mires. [Tú] = nadie lo ha visto todavía.
Superado y quitado de la lista: la sección 1 entera, 2.1 a 2.8, 2.11, 3.1 a 3.4, 3.6 a 3.8, 3.11, 3.12, la sección 4 y 5.1 a 5.6.

## Si algo falla
Indica el número, qué hiciste y qué viste. Captura desde `foot`: `grim ~/fallo-3.5.png`. Registro de la sesión: `~/.local/state/ede/compositor.log`.

## 2. Compositor y sesión
- [ ] **2.9 El .deb** [Tú]: en una VM sid limpia, `tools/make-deb.sh --deps`, `sudo apt install ./ede_*.deb` y arrancar EDE (gestor de acceso o `startede-compositor`).
- [ ] **2.10 Hardware real** [Tú], cuando lo haya: touchpad (toque, desplazamiento natural, pausa al escribir) y velocidad del ratón.
## 3. Panel y applets
- [ ] **3.5 Super y Escape** [Tú]: siguen funcionando después de que otra ventana haya tomado el foco.
- [ ] **3.9 Bandeja del sistema** [Tú]: vacía no ocupa sitio; con un indicador (`nm-applet --indicator`, sin instalar) funcionan icono, menú y clic.
- [ ] **3.10 Batería** [Tú]: sin batería el applet se oculta sin errores.

## 4. Escritorio
## 5. Configuración
- [ ] **5.17 ede-input-conf, zurdos** [Tú]: «Left-handed» y aplicar; el botón derecho hace clic y el izquierdo abre los menús; al desmarcarlo vuelven.
- [ ] **5.7 ede-shortcuts-conf** [Tú]: añade Super+T con `foot`, púlsalo, cámbialo y bórralo. Borra Alt+F9: deja de funcionar y sigue borrado tras reiniciar.
- [ ] **5.8 ede-keyboard-conf** [Tú]: cambiar la distribución se aplica al momento y la bandera la sigue.
- [ ] **5.9 ede-timedate, calendario** [VM]: día de hoy correcto, semana empezando en lunes, nombres en español, flechas entre meses y años, aviso con la distancia en días o meses.
- [ ] **5.10 ede-timedate, 12/24 h** [VM]: la elección se guarda y la usa el reloj.
- [ ] **5.11 ede-timedate, hora y zona** [Tú]: necesita polkit; sin agente debe avisar, no colgarse.
- [ ] **5.12 ede-preferred-applications** [Tú]: elige navegador, terminal y gestor de archivos; se usan.
- [ ] **5.13 ede-screensaver-conf** [Tú]: guardar aplica el bloqueo y el apagado tras el tiempo elegido.


## 6. Aplicaciones
- [ ] **6.1 ede-ide** [VM]: abre desde el menú y con `ede-ide fichero.c:12`; resaltado, buscar y reemplazar, ir a línea, marcadores, pestañas; F9 compila, clic en el error salta a él, F5 ejecuta; se guardan preferencias y sesión; imprimir a PDF.
- [ ] **6.2 ede-dialog** [Tú]: `ede-dialog --error "texto"` muestra el aviso; lanzar algo sin ejecutable muestra el error.
- [ ] **6.3 ede-help** [Tú] (con navegador): abre la ayuda; sin navegador avisa.
- [ ] **6.4 Entrada «Debian Reference»** (en curso en otro hilo): sin navegador debe mostrar un aviso.
- [ ] **6.5 ede-calc** [Tú]: sumas normales; 1/0 da «Error».
- [ ] **6.6 ede-image-view** [Tú]: abre PNG, JPG y SVG.
- [ ] **6.7 ede-tip** [Tú]: consejos del día.
- [ ] **6.8 ede-about** [Tú]: se abre.
- [ ] **6.9 Ejecutar programa (ede-launch)** [Tú]: ejecuta lo que se escribe.
- [ ] **6.10 Diálogos centrados** [VM]: `ede-launch --launch browser` sin navegador y «Logout» del menú salen centrados, con el icono alineado con el texto.
- [ ] **6.10 bis ede-notify-daemon** [Tú]: varias notificaciones sin solaparse; acciones.
- [ ] **6.11 ede-bug-tools** [Tú]: `ede-bug-report` abre una incidencia en GitHub; `ede-crasher` aparece al provocar un cierre.
- [ ] **6.12 ede-files** [Tú]: «File Manager» en Accesorios; doble clic en una carpeta del escritorio (también con espacios); copiar, mover, borrar, papelera, arrastrar y soltar, «abrir con».

## 7. Juegos
- [ ] **7.1 Iconos y menú** [VM]: los ocho juegos están en Juegos, cada uno con su icono.
- [ ] **7.2 emines** [Tú]: tres niveles, banderas, acorde, teclado (flechas, espacio, `f`); el primer clic nunca es mina.
- [ ] **7.3 esudoku** [Tú]: fácil, medio, difícil; marcas, pista, comprobar, teclado.
- [ ] **7.4 ecasino** [Tú]: ofrece Casino, Solitaire o Quit; en el solitario, robar una o tres, deshacer, mover cartas y enviar a la base.
- [ ] **7.5 echess** [Tú]: jugadas legales, enroque, al paso, coronación, jaque y mate, deshacer, pista, girar, 4 niveles.
- [ ] **7.6 eck, equbix, emastermind, exbill** [Tú]: se puede jugar.

## 8. Sesión
- [ ] **8.1 Arranque automático** [Tú]: arrancan los programas de `~/.config/autostart` y `/etc/xdg/autostart`.
- [ ] **8.2 Cambio de resolución en caliente** [Tú]: escritorio y panel se adaptan.
- [ ] **8.3 Teclado español** [Tú]: en todas las ventanas y en la pantalla de bloqueo.
- [ ] **8.4 Servicios D-Bus reales** [Tú]: UPower, logind y timedated.

## 9. Accesibilidad
- [ ] **9.1 Orca con un programa GTK** [Tú]: `sudo apt install orca` y ver si funciona en el compositor propio.

## 10. Login gráfico
Sale al arrancar (consola 7). Si falla: Ctrl+Alt+F2, entra y `sudo systemctl disable --now greetd`.
- [x] **10.1 Entrar** [VM]: tras reiniciar sale la ventana con el último usuario; con la contraseña buena arranca EDE en español; con una mala avisa y deja repetir.
- [x] **10.2 Cerrar sesión** [Tú]: «Log out» vuelve a la pantalla de acceso.
- [ ] **10.3 Botones** [Tú]: Reiniciar y Apagar.
- [ ] **10.6 Suspender** [Tú, en un equipo real]: el equipo duerme y despierta. En la VM no despertó (21-12) y hubo que reiniciarla; el botón se queda.
- [ ] **10.4 Elecciones** [Tú]: otra sesión, otro teclado, usuario «Otro...».
- [ ] **10.5 Pantalla de acceso (Configuración)** [VM, solo la ventana]: al Guardar pide la contraseña; color, imagen, acceso automático y desactivar el login gráfico se aplican al reiniciar. Guardar con contraseña, probado el 21-12; y el acceso automático también; falta ver aplicados el color, la imagen y la desactivación.

Para 6.3, 6.4 y otras con navegador: `sudo apt install firefox-esr`.
