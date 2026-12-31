-- Default values of the package database (ede.db). Anything the user can change
-- lives here or in the user's database, never in the code (the code keeps only
-- safeguards, see ede/docs/00-directrices.md).

INSERT INTO settings (key, value) VALUES
    -- keyboard.layout, .variant and .options have no default on purpose: without the
    -- user's own value the system keyboard is used (edelib/CompositorSession.h)
    -- clock.format ('12' or '24') has no default on purpose either: without the user's own
    -- value the locale (LC_TIME) decides (edelib/ClockFormat.h)
    ('keyboard.repeat_rate',  '25'),
    ('keyboard.repeat_delay', '600'),
    -- accessibility keys (the compositor does them): sticky, slow (ms, 0: off) and bounce
    -- keys (ms, 0: off), the number pad as a mouse (with its speed in pixels per second), a
    -- notice when Caps Lock or Num Lock changes, and the step of the screen magnifier
    ('keyboard.sticky_keys',      '0'),
    ('keyboard.slow_keys_ms',     '0'),
    ('keyboard.bounce_keys_ms',   '0'),
    ('keyboard.mouse_keys',       '0'),
    ('keyboard.mouse_keys_speed', '800'),
    ('keyboard.toggle_notice',    '0'),
    ('magnifier.step',            '1.5'),
    -- mice, touchpads and the cursor (a setting that is not here is left to libinput)
    ('pointer.natural_scroll',  '0'),
    ('pointer.accel_profile',   'adaptive'),
    ('touchpad.tap',            '1'),
    ('touchpad.natural_scroll', '0'),
    ('touchpad.disable_while_typing', '1'),
    ('cursor.theme',            ''),
    ('cursor.size',             '24'),
    -- window frames drawn by the compositor and where windows open (colours are #rrggbb)
    ('decoration.title_height', '24'),
    ('decoration.rounded',      '0'),
    ('decoration.border_width', '4'),
    ('decoration.font',         'sans:size=10'),
    ('decoration.active_bg',    '#2f5d8a'),
    ('decoration.active_fg',    '#ffffff'),
    ('decoration.inactive_bg',  '#4a4a4a'),
    ('decoration.inactive_fg',  '#c0c0c0'),
    ('window.placement',        'cascade'),
    ('window.double_click_ms',  '400'),
    ('window.taskbar_all_workspaces', '0'),
    -- workspaces: their names (the pager and the notice on a switch show them) and how long
    -- the notice stays, in ms (0: no notice)
    ('workspace.count',       '4'),
    ('workspace.1.name',      'Workspace 1'),
    ('workspace.2.name',      'Workspace 2'),
    ('workspace.3.name',      'Workspace 3'),
    ('workspace.4.name',      'Workspace 4'),
    ('workspace.notice_ms',   '1000'),
    -- the web browser (ede-web): first page, search address (%s: the words), download
    -- folder (empty: the one of the account), history entries kept and page zoom (%)
    ('web.homepage',          'about:blank'),
    ('web.search',            'https://duckduckgo.com/?q=%s'),
    ('web.download_dir',      ''),
    ('web.history_size',      '1000'),
    ('web.zoom',              '100'),
    ('desktop.color',         '1866896640'),
    ('desktop.wallpaper_use', '1'),
    -- a name without a directory is looked up in the wallpapers of the data directories
    ('desktop.wallpaper',     'raindrops-1600x1200.jpg'),
    ('desktop.wallpaper_mode','1'),
    ('icons.label_background','827223040'),
    ('icons.label_foreground','7'),
    ('icons.label_fontname',  ''),
    ('icons.label_maxwidth',  '55'),
    ('icons.label_transparent','1'),
    ('icons.label_visible',   '1'),
    ('icons.one_click_exec',  '0'),
    ('icons.show_home',       '1'),
    ('icons.show_trash',      '1'),
    ('media.automount',       '1'),
    -- weather applet: the place is chosen in ede-weather; nothing is sent until then
    ('weather.forecast_url',  'https://api.open-meteo.com/v1/forecast'),
    ('weather.search_url',    'https://geocoding-api.open-meteo.com/v1/search'),
    ('weather.refresh_minutes', '30'),
    -- ede-updates --watch: hours between checks for updates (0: never)
    ('updates.check_hours',   '24'),
    -- look of the EDE programs (ede-appearance); foreground, style and font size have no
    -- default: FLTK's own are used
    ('theme.background',      '#dcdee3'),
    ('theme.background2',     '#efefef'),
    ('theme.icons',           'Papirus'),
    ('theme.rounded',         '0'),
    ('theme.rounded_menus',   '0'),
    ('theme.rounded_popups',  '0'),
    ('theme.rounded_panel',   '0'),
    -- preferred applications (ede-preferred-applications, ede-launch); the x-* commands
    -- are the Debian alternatives
    ('terminal.font',         'monospace'),
    ('terminal.font_size',    '13'),
    ('terminal.scheme',       'ede-dark'),
    ('terminal.scrollback',   '10000'),
    ('preferred.terminal',    'ede-terminal'),
    ('preferred.browser',     'ede-web'),
    ('preferred.mail',        'ede-mail'),
    ('preferred.file_manager','ede-files'),
    -- ede-idle: minutes before the lock and before the screen goes off (0: never)
    ('idle.lock_after',       '10'),
    ('idle.screen_off_after', '15'),
    ('idle.lock_before_sleep','1'),
    ('panel.keyboard_flag',   '1'),
    ('panel.position',        '1'),
    ('panel.width',           '100'),
    ('panel.hider',           '1'),
    ('panel.autohide',        '0'),
    ('panel.dropdown',        '0'),
    -- left side from the left, then the right side from the right edge (ede-panel-conf)
    ('panel.applets',         'start_menu,pager,taskbar,clock,keyboard_layout,battery_monitor,volume,brightness,network,bluetooth,clipboard,removable_media,updates,system_tray');

INSERT INTO bindings (combo, action, arg) VALUES
    ('Ctrl+Alt+F1',  'switch-vt', '1'),
    ('Ctrl+Alt+F2',  'switch-vt', '2'),
    ('Ctrl+Alt+F3',  'switch-vt', '3'),
    ('Ctrl+Alt+F4',  'switch-vt', '4'),
    ('Ctrl+Alt+F5',  'switch-vt', '5'),
    ('Ctrl+Alt+F6',  'switch-vt', '6'),
    ('Ctrl+Alt+F7',  'switch-vt', '7'),
    ('Ctrl+Alt+F8',  'switch-vt', '8'),
    ('Ctrl+Alt+F9',  'switch-vt', '9'),
    ('Ctrl+Alt+F10', 'switch-vt', '10'),
    ('Ctrl+Alt+F11', 'switch-vt', '11'),
    ('Ctrl+Alt+F12', 'switch-vt', '12'),
    ('Ctrl+Alt+BackSpace', 'exit', ''),
    ('Super+L', 'exec', 'ede-screen-lock'),
    ('Super_L', 'layer-menu', 'ede-panel ede-panel --start-menu'),
    ('Super_R', 'layer-menu', 'ede-panel ede-panel --start-menu'),
    ('Alt+F4',  'close-window',    ''),
    ('Alt+F10', 'maximize-window', ''),
    ('Alt+F9',  'minimize-window', ''),
    ('Alt+Shift+F9', 'restore-window', ''),
    ('Super+Tab',  'cycle-window',  ''),
    ('Alt+Tab',    'cycle-window',  ''),
    ('Ctrl+Alt+Left',  'prev-workspace', ''),
    ('Ctrl+Alt+Right', 'next-workspace', ''),
    ('Ctrl+Alt+1', 'workspace', '1'),
    ('Ctrl+Alt+2', 'workspace', '2'),
    ('Ctrl+Alt+3', 'workspace', '3'),
    ('Ctrl+Alt+4', 'workspace', '4'),
    ('Super+Alt+1', 'move-to-workspace', '1'),
    ('Super+Alt+2', 'move-to-workspace', '2'),
    ('Super+Alt+3', 'move-to-workspace', '3'),
    ('Super+Alt+4', 'move-to-workspace', '4'),
    ('Ctrl+Alt+Tab',     'cycle-panels', ''),
    ('Super+plus',  'zoom-in',    ''),
    ('Super+equal', 'zoom-in',    ''),
    ('Super+minus', 'zoom-out',   ''),
    ('Super+KP_Add',      'zoom-in',  ''),
    ('Super+KP_Subtract', 'zoom-out', ''),
    ('Super+0',     'zoom-reset', ''),
    ('Super+Alt+S', 'exec',       'ede-accessibility-conf --screen-reader toggle'),
    ('Print',       'exec',       'ede-screenshot --screen'),
    ('Shift+Print', 'exec',       'ede-screenshot --region'),
    ('Ctrl+Print',  'exec',       'ede-screenshot --window'),
    ('Ctrl+Shift+Print', 'exec',  'ede-screenshot --record'),
    ('XF86MonBrightnessUp',   'exec', 'brightnessctl --quiet --class=backlight set 5%+'),
    ('XF86MonBrightnessDown', 'exec', 'brightnessctl --quiet --class=backlight --min-value=1 set 5%-'),
    ('Ctrl+Shift+Escape', 'exec', 'ede-sysmon'),
    ('Alt+Button1', 'move-window', ''),
    ('Alt+Button3', 'resize-window', '');
