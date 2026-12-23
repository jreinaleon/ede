# ede-users

User accounts (catalogue no. 30): add and delete users, change the full name and the
password, give or take administrator rights, lock and unlock. New (2026-12-23). It is a front
end of accountsservice on the system bus; there is no daemon or privileged helper of our own,
polkit asks for what needs a password.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)), with sdbus-c++; libcrypt
- at run time: accountsservice; ede-polkit-agent for the password. Without accountsservice the
  window says so.

## Build

`tools/build.sh ede-users` from the root of `ede`; tests with `--tests`.

## Specification

- `core/model.{h,cpp}`: an account, what may be done with it (`allowed`), the checks on names
  and the password hash. No D-Bus calls, no user texts.
- `core/client.{h,cpp}`: the calls to accountsservice, all asynchronous. The list is what the
  service remembers plus the people of `/etc/passwd` (uids of `/etc/login.defs`); system
  accounts and root are not shown.
- `ede-users.cpp`, `dialogs.cpp`: the window.
- The password is hashed here (`crypt`, the system's best method); the clear text does not
  leave the program and its fields are blanked.
- Safeguards:
  - Oneself can't be deleted or locked; nor can a user who is logged in be deleted.
  - The only administrator able to log in can't be deleted, locked or made standard.
  - Network accounts are only shown.
  - Deleting keeps the home folder unless the box is marked. Deleting, locking and changing
    the account type ask first. Before every change the list is read again and nothing is done
    if the account is no longer what was shown.

## Traps

- A new account is locked until it has a password: if the second step fails, the window says so.
- Changing a password here does not change the one of the keyring (gnome-keyring keeps the
  old one until it is changed there).
- accountsservice answers a cancelled password window like a refusal (`PermissionDenied`).

## Pending

- No change of the user name, home folder, shell, picture or other groups (printers, logs);
  no automatic login (it is in "Login screen", `ede-login-conf`).
- No manual in EDE's help. Its own GitHub repository is not created.

## How to test

- `ctest`: `users-model` (accounts made up in the test) and `users-accounts`, which needs
  root, a running accountsservice and polkit and `EDE_USERS_TEST_REAL=1`; it adds the account
  `edeuserstest` and deletes it.

## Tests in the VM

- ⬜ Test 5.21 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
