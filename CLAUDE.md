# ede-notify-daemon

Servidor de notificaciones org.freedesktop.Notifications; las notificaciones son capas de layer-shell.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.0))
- ede-fltk

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- Notify devuelve el id, replaces_id, CloseNotification, señal NotificationClosed con razón 1/2/3; capacidades body e icon-static.
- Las críticas no caducan; expire_timeout=0 significa «nunca».

## Pendiente

- Recolocar las demás cuando se cierra una.
- Acciones (ActionInvoked), imágenes en hints, tiempo por urgencia.

## Cómo probar

- notify-send, gdbus call, dbus-monitor.

## Pruebas en la VM

- ✅ Normales caducan, críticas se quedan.
- ⬜ Varias a la vez sin solaparse; acciones.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
