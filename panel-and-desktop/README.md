# panel-and-desktop

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

What the user sees all the time: the panel and the desktop (background and icons). The panel's applets are in [`applets/`](applets/).

| Component | What it is |
|---|---|
| [`ede-panel`](ede-panel/) | Panel: a layer-shell top layer anchored at the bottom, loading of .so applets, Hider, and the applet SDK (Applet.h, AppletHover.h, find_package(ede-panel-sdk)) |
| [`ede-desktop`](ede-desktop/) | Desktop: a layer-shell background layer with the wallpaper, the icons of ~/Desktop and a context menu |
