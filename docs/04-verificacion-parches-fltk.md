# Verificación de los parches Wayland de FLTK (layer-shell, menús, tooltips)

Plan aportado por Jose el 2026-12-10 para auditar los parches de FLTK (`ede-fltk/patches` sobre 1.4.3; ramas del fork `jreinaleon/fltk` sobre `master`). **Hecho en la nube el 2026-12-10**; queda solo lo marcado «VM».

Leyenda: ✅ hecho · 🔶 en parte · ⬜ pendiente.

**Conclusión:** los parches 0001–0003 no han dado ningún fallo: ni de protocolo, ni de memoria, ni de comportamiento. Las pruebas sacaron a la luz un fallo de FLTK 1.4.3 (nuevo parche **0004**) y nueve de EDE, todos arreglados (entonces en la rama `claude/C01-deps`, hoy en los repos de cada componente).

## Entorno de prueba (nube)
- labwc 0.7.1, sway 1.9 y weston 13, todos headless; salida de 1280×800; trazas `WAYLAND_DEBUG`; capturas con `grim`.
- FLTK + edelib + ede compilados con `-fsanitize=address,undefined -g -O1 -Wall -Wextra` en un prefijo aparte.
- Entrada con **`vinput`**, un cliente propio con ratón y teclado virtuales persistentes. Con `wlrctl`/`wtype` el asiento pierde el ratón o el teclado en cada orden y las pruebas de menús dan falsos fallos.

## 1. Integridad de parches y compilación
- ✅ Los parches aplican limpios sobre 1.4.3 (`git am`) y sobre `master` (ramas del fork); 0001–0004 comprobados en un clon limpio de `release-1.4.3`.
- ✅ Cada commit compila por separado, solo Wayland. `master` + 0004 compila sin avisos.
- ✅ Protocolo generado con `wayland-scanner`; macro `namespace` en los dos drivers.
- ✅ **FLTK + edelib + ede con ASan/UBSan**: de los 2048 avisos de `-Wall -Wextra`, ninguno cae en las líneas de los parches. Escalas, menús, tooltips, Hider y cierre, sin errores de ASan ni de UBSan. Fugas encontradas y arregladas, ninguna de FLTK:
  - edelib `8201e06`: `EdbusConnection` no liberaba el error de una conexión fallida (bandeja y batería sin bus o sin UPower).
  - ede `11e615b`: el lector de menús XDG perdía el nodo raíz de la segunda pasada.
  - ede `3c620e2`: ede-about perdía una copia del texto y dejaba un byte sin inicializar.
  - Lo que queda son cachés de fontconfig y pango al salir (suprimidas).
- 🔶 Aviso de ASan *ODR violation*: edelib estática va a la vez en `ede-panel` y en cada applet `.so`, así que hay dos copias de los singletons. No es de FLTK (con `ede-core` compartida puede haber quedado resuelto; por comprobar).

## 2. Protocolo y ciclo de vida de `layer_surface`
- ✅ Secuencia de arranque vista en trazas; sin `wl_display.error` en labwc 0.7.1/0.8.3 ni en sway.
- ✅ **200 ciclos `hide()`/`show()`** de una ventana de capa (programa `layer_test`, con ASan): 201 `get_layer_surface`, 201 `zwlr_layer_surface_v1.destroy`, 201 `wl_surface.destroy` y 201 búferes creados y destruidos; sin errores ni fugas. Nota: un programa de prueba no puede usar `Fl::run()`, que termina en cuanto no queda ninguna ventana visible.
- ✅ **Degradación sin layer-shell (weston)**: `fl_wl_layer_shell_available()` = 0 y la ventana queda como `xdg_toplevel` sin decoraciones; panel y escritorio arrancan y se cierran limpios. Antes hubo que arreglar FLTK: **cualquier** programa FLTK 1.4.3 (también una ventana normal) se caía al arrancar en weston headless. Weston anuncia `wl_data_device_manager` sin `wl_seat`, el `seat` se creaba sin inicializar `pointer_outputs` y `output_done()` recorría la lista. También pasa en `master`. **Parche 0004** (ede `b697d66`; rama del fork `wayland-seat-init`, `fc1ca7a`).
- ✅ **Evento `closed`**: labwc 0.7.1 no lo manda (al apagar la salida pasa la superficie a otra, y con ninguna la deja viva). En sway sí: `closed` → `FL_CLOSE` → `destroy`, sin errores. Pero con la callback por defecto el **panel y el escritorio terminaban**. Arreglado en ede `26a4900`: se destruye solo la superficie y se vuelve a crear un segundo después, en otra salida o cuando vuelva alguna. Probado en sway apagando una salida, las dos y encendiendo otra vez; se conservan applets, iconos y fondo.

## 3. Menús, submenús y `xdg_popup_grab`
- ✅ Menú y submenús se cierran al pulsar fuera; Escape cierra antes los submenús (VM, labwc 0.8.3).
- ✅ Los tooltips no llevan grab.
- ✅ **Tanda de 12 vueltas en sway** alternando apertura con ratón o con Super y cierre con clic fuera, opción (About EDE) o Escape: **12/12 aperturas a la primera**, todos los popups destruidos tras cada cierre y Escape cerrando siempre.
- ✅ **Serial del grab**: coincide con el del clic al abrir con ratón y con el de la tecla al abrir con Super (p. ej. `grab(seat, 29)` tras `key(29, …, 125, 1)`).
- Fallos de EDE vistos en la tanda y arreglados:
  - ede `eda9a2d`: el panel descartaba el clic si `Fl::belowmouse()` era el propio panel, lo que pasa tras un `enter` sin movimiento (sway, o al cerrarse una ventana bajo el puntero quieto).
  - ede `e797a5c`: Super solo abría el menú si el botón tenía el foco; fallaba tras cerrar con un clic fuera.
- 🔶 **labwc 0.7.1**: en cuanto otra ventana se lleva el foco del teclado, el panel (`on_demand`) no lo recupera al pulsar sobre él, ni el grab del menú se lo da. Desde entonces no le llegan ni Super ni Escape. Con ratón, 6/6. sway sí devuelve el foco, así que es de labwc 0.7.1. **VM**: comprobarlo en 0.8.3 (ver «Pendiente en la VM»).

## 4. Tooltips sin entrada del puntero
- ✅ Región de entrada vacía (parche 0003); la rueda y el clic llegan al applet con el tooltip visible (nube y VM); no roba el siguiente clic en labwc 0.8.3.

## 5. HiDPI, escalado fraccional y cambios dinámicos
En FLTK 1.4 hay **dos escalados**: la escala de salida (`wl_output.scale`, entera; con 1,25–1,75 labwc envía 2 y reduce) va por `set_buffer_scale`, y `Fl::screen_scale()` es el **zoom de FLTK** (`FLTK_SCALING_FACTOR`, Ctrl +/−). Las fórmulas `int(W * f)` y `ceil(width / f)` solo intervienen con el zoom.
- ✅ **Escala de salida 1–2 en caliente**: un `configure` por cambio (sin bucles), ancho lógico correcto, zona exclusiva respetada (foot maximizado = salida − 35 − barra de título), menús y tooltips bien colocados. Repetido con ASan.
- ✅ **Zoom de FLTK 1,25–2**: alto y zona exclusiva 43/52/61/70 px, sin bucles.
- 🔶 **1 px con zoom 1,75**: búfer de 1281 px para 1280 y se pierde el borde derecho. Es el mismo `ceil` que en las ventanas normales de FLTK y solo pasa con zoom no entero; no se corrige (se podría con `wp_viewporter`).
- ✅ **Hider en caliente**: con escala ≠ 1 el panel desaparecía (margen mayor que la salida y ancho negativo); arreglado en ede `d266fa8`. Tres ciclos a 1,5, a 2 y con zoom 1,75.
- ⬜ Caso límite: cambiar la resolución **con el panel plegado** (pendiente en `ede-panel`).
- Visto de paso (`ede-desktop`): con escala 2 el icono del escritorio queda medio tapado por el panel; `fix_position()` no cuenta la zona del panel ni la etiqueta y no devuelve los iconos a su sitio.

## Otros fallos encontrados por el camino
- ede `f2f0d86`: con **SIGTERM**, el panel y el escritorio hacían todo el cierre dentro del manejador de la señal. Con dos señales, o con una que llegara al hilo de pango, `hide()` se ejecutaba dos veces a la vez: ASan mostró uso de memoria liberada y el panel se quedaba colgado sin salir. Ahora la señal solo escribe en un *self-pipe* y el cierre se hace en el bucle principal. Probado con tres señales por proceso, una de ellas al hilo de pango.
- FLTK 1.4.3 se cae (`wl_keyboard_modifiers`, `xkb_state` nulo) si el compositor manda `modifiers` sin mapa de teclas; visto con labwc 0.7.1 tras quitar un teclado virtual. `master` ya lo protege; comprobar al subir a 1.4.5.

## Pendiente en la VM (labwc 0.8.3, con los repos al día)
1. Abrir una ventana (p. ej. About EDE), cerrarla, pulsar en una zona vacía del panel y pulsar Super: ¿se abre el menú? Con el menú abierto, ¿lo cierra Escape?
2. Ventana del volumen con alguna escala (`wlr-randr --output … --scale 1.5`): posición del deslizador.
3. Plegar y desplegar el panel con la flecha ▸ a escala 1,5.
4. Desconectar el monitor no se puede probar en la VM; está cubierto en la nube con sway.
