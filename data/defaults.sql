-- Default values of the package database (ede.db). Anything the user can change
-- lives here or in the user's database, never in the code (the code keeps only
-- safeguards, see ede/docs/00-directrices.md).

INSERT INTO settings (key, value) VALUES
    ('keyboard.layout',       'us'),
    ('keyboard.variant',      ''),
    ('keyboard.options',      ''),
    ('keyboard.repeat_rate',  '25'),
    ('keyboard.repeat_delay', '600'),
    -- window frames drawn by the compositor and where windows open (colours are #rrggbb)
    ('decoration.title_height', '24'),
    ('decoration.border_width', '4'),
    ('decoration.font',         'sans:size=10'),
    ('decoration.active_bg',    '#2f5d8a'),
    ('decoration.active_fg',    '#ffffff'),
    ('decoration.inactive_bg',  '#4a4a4a'),
    ('decoration.inactive_fg',  '#c0c0c0'),
    ('window.placement',        'cascade'),
    ('window.double_click_ms',  '400'),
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
    ('panel.position',        '1'),
    ('panel.width',           '100'),
    ('panel.hider',           '1'),
    ('panel.applets',         'start_menu,quick_launch,pager,clock,taskbar,keyboard_layout,volume,battery_monitor,cpu_monitor,mem_monitor,system_tray');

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
    ('Alt+F4',  'close-window',    ''),
    ('Alt+F10', 'maximize-window', ''),
    ('Alt+F9',  'minimize-window', ''),
    ('Alt+Shift+F9', 'restore-window', ''),
    ('Alt+Button1', 'move-window', ''),
    ('Alt+Button3', 'resize-window', '');
