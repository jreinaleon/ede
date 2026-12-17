# ede-shutdown

Diálogo de salida: cerrar sesión (SIGTERM a LABWC_PID), apagar y reiniciar por logind.

Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).
Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo
`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y
el código de este repo; consulta `docs/` solo si la tarea cruza componentes.

## Depende de

- ede-core (edelib y reglas CMake: find_package(ede-core 3.3))

## Compilar

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).

## Especificación

- CanPowerOff/CanReboot → PowerOff/Reboot(true); sin logind, preguntar si usar shutdown.
- Todo lo privilegiado pasa por polkit.

## Pendiente

- Suspender e hibernar (CanSuspend/Suspend).

## Cómo probar

- Bus de sistema privado con logind simulado.

## Pruebas en la VM

- ⬜ (8.1.7) Log out en el compositor propio termina la sesión (`exit` por el IPC); apagar y reiniciar siguen bien con polkitd.
- ✅ Cerrar sesión, apagar y reiniciar.

## Normas

- Comentarios del código y mensajes de commit en inglés.
- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.
- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.
