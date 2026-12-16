-- Default values of the package database (ede.db). Anything the user can change
-- lives here or in the user's database, never in the code (the code keeps only
-- safeguards, see ede/docs/00-directrices.md).

INSERT INTO settings (key, value) VALUES
    ('keyboard.layout',       'us'),
    ('keyboard.variant',      ''),
    ('keyboard.options',      ''),
    ('keyboard.repeat_rate',  '25'),
    ('keyboard.repeat_delay', '600');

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
    ('Alt+Button1', 'move-window', ''),
    ('Alt+Button3', 'resize-window', '');
