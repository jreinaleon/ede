#!/usr/bin/env python3
"""
Split the ede repository into one repository per component, keeping the history.

  tools/split/split-repos.py --src DIR [--branch BRANCH] [--work DIR] [--only NAME...]
                             [--push --owner OWNER]

--src     a clone of ede with the full history (not shallow), at the branch to split
--work    where the new repositories are written (default: ./ede-split)
--only    split only these components
--push    create each repository on GitHub (public, with gh) and push its main branch

For every component directory (see components.py) the new repository keeps:
  - the directory, moved to the root of the repository;
  - the older paths of its files (git log --follow), so the history before the
    restructuring is still there (old commits show the files where they were);
and gets a final commit with CLAUDE.md (its own documentation), a README.md if it had
none, .gitignore and a CI workflow that calls jreinaleon/ede's reusable workflow.
Commits by "Jose <jose@localhost>" are rewritten to Jose Reina Leon <jreinaleon@gmail.com>.

Needs git-filter-repo (pip install git-filter-repo) and, for --push, gh logged in.
"""
import argparse, os, shutil, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from components import C  # noqa: E402

MAILMAP = "Jose Reina Leon <jreinaleon@gmail.com> Jose <jose@localhost>\n"
TRAILER = ""  # set with --trailer (e.g. Co-Authored-By lines)


def sh(*args, cwd=None, capture=False):
    r = subprocess.run(args, cwd=cwd, check=True, text=True,
                       stdout=subprocess.PIPE if capture else None)
    return r.stdout if capture else None


def history_paths(src, comp):
    """The component's directory plus every older path of the files it has now."""
    files = sh('git', 'ls-files', comp, cwd=src, capture=True).split()
    paths = {comp + '/'}
    for f in files:
        out = sh('git', 'log', '--follow', '--name-only', '--format=', '--', f, cwd=src, capture=True)
        for p in out.split('\n'):
            p = p.strip()
            if p and not p.startswith(comp + '/'):
                paths.add(p)
    return sorted(paths)


def claude_md(name, d):
    deps = ['ede-core (edelib y reglas CMake: find_package(ede-core 3.0))'] if d['kind'] != 'fltk' else []
    if d['kind'] == 'applet':
        deps.append('ede-panel instalado, por su SDK (find_package(ede-panel-sdk 3.0))')
    deps += [x for x in d['deps'] if not (d['kind'] == 'applet' and x == 'ede-panel')]
    L = [f'# {name}', '', d['desc'], '',
         'Componente de EDE Desktop 3.0 (Wayland nativo sobre labwc, FLTK 1.4 parcheada, C++23).',
         'Las normas comunes (directrices, lista de repositorios, orden de pruebas) están en el repo',
         '`jreinaleon/ede`, carpeta `docs/`. Para trabajar en este componente basta con este fichero y',
         'el código de este repo; consulta `docs/` solo si la tarea cruza componentes.', '']
    if deps:
        L += ['## Depende de', ''] + [f'- {x}' for x in deps] + ['']
    L += ['## Compilar', '']
    if d['kind'] == 'fltk':
        L += ['```sh', './build-fltk.sh BUILD_DIR PREFIX && cmake --install BUILD_DIR/fltk', '```', '']
    else:
        L += ['```sh',
              'cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX',
              'cmake --build build && cmake --install build', '```', '',
              'Con `$PREFIX` donde están instalados FLTK parcheada y ede-core (en la VM `~/ede-work/install`, en el paquete `/opt/ede`).', '']
    for title, key in [('Especificación', 'spec'), ('Pendiente', 'pending'), ('Cómo probar', 'tests'),
                       ('Pruebas en la VM', 'vm')]:
        if d[key]:
            L += [f'## {title}', ''] + [f'- {x}' for x in d[key]] + ['']
    L += ['## Normas', '',
          '- Comentarios del código y mensajes de commit en inglés.',
          '- Solo Wayland: nada de X11. Plataforma mínima: Debian 13.',
          '- Si se cambia algo de este fichero (estado, pendientes), actualizarlo en el mismo commit.', '']
    return '\n'.join(L)


def readme(name, d):
    return (f'# {name}\n\n{name} is a component of EDE Desktop 3.0, a lightweight Wayland desktop '
            f'(labwc, FLTK 1.4).\n\nSee CLAUDE.md (in Spanish) for what it does, how to build it and '
            f'its pending work, and https://github.com/jreinaleon/ede for the whole desktop.\n')


def ci_yml(d):
    if d['kind'] == 'fltk':
        return """name: CI

on:
  push:
  pull_request:
  workflow_dispatch:

jobs:
  build:
    runs-on: ubuntu-latest
    container: debian:trixie
    steps:
      - run: |
          apt-get update
          apt-get install -y --no-install-recommends git ca-certificates build-essential cmake \\
            ninja-build pkg-config libwayland-dev wayland-protocols libxkbcommon-dev \\
            libpango1.0-dev libcairo2-dev libdbus-1-dev libpng-dev libjpeg-dev zlib1g-dev
      - uses: actions/checkout@v4
      - run: ./build-fltk.sh "$PWD/build" /opt/ede && cmake --install build/fltk
"""
    sdk = 'true' if d['kind'] == 'applet' else 'false'
    return f"""name: CI

on:
  push:
  pull_request:
  workflow_dispatch:

jobs:
  build:
    uses: jreinaleon/ede/.github/workflows/component.yml@main
    with:
      panel-sdk: {sdk}
"""


def remote_state(owner, name):
    """'pushed' (has branches), 'empty' (created, nothing pushed) or 'missing'."""
    url = f'https://github.com/{owner}/{name}.git'
    r = subprocess.run(['git', 'ls-remote', '--heads', url], text=True, capture_output=True,
                       env=dict(os.environ, GIT_TERMINAL_PROMPT='0'))
    if r.returncode == 0 and r.stdout.strip():
        return 'pushed'
    r = subprocess.run(['gh', 'api', f'repos/{owner}/{name}', '--jq', '.name'], text=True, capture_output=True)
    return 'empty' if r.returncode == 0 else 'missing'


def publish(dst, owner, name, desc):
    """Create the repository (retrying: GitHub limits creating many in a row) and push main."""
    state = remote_state(owner, name)
    if state == 'missing':
        # GitHub's secondary limit ("created too many repositories, too quickly") lasts a
        # while: wait 10 minutes per attempt, up to about 3 hours, so the run can be left alone
        for attempt in range(1, 19):
            r = subprocess.run(['gh', 'repo', 'create', f'{owner}/{name}', '--public', '--description', desc],
                               text=True, capture_output=True)
            if r.returncode == 0 or remote_state(owner, name) != 'missing':
                break
            limited = 'too quickly' in r.stderr
            wait = 600 if limited else 30 * attempt
            print(f'{name}: gh repo create failed (attempt {attempt}), retrying in {wait // 60} min: '
                  f'{r.stderr.strip()}', flush=True)
            time.sleep(wait)
        else:
            sys.exit(f'{name}: could not create the repository')
    sh('git', 'remote', 'add', 'origin', f'https://github.com/{owner}/{name}.git', cwd=dst)
    for attempt in range(1, 4):
        if subprocess.run(['git', 'push', '-q', '-u', 'origin', 'main'], cwd=dst).returncode == 0:
            break
        time.sleep(20 * attempt)
    else:
        sys.exit(f'{name}: could not push')
    if state == 'missing':
        time.sleep(60)  # one new repository a minute, to stay under the limit


def split_one(src, branch, work, name, d, push, owner):
    if push and remote_state(owner, name) == 'pushed':
        print(f'{name}: already on GitHub, skipped', flush=True)
        return
    dst = os.path.join(work, name)
    if os.path.exists(dst):
        shutil.rmtree(dst)
    paths = history_paths(src, name)
    sh('git', 'clone', '-q', '--no-local', '-b', branch, src, dst)
    sh('git', 'remote', 'remove', 'origin', cwd=dst)
    with open(os.path.join(dst, '.paths'), 'w') as f:
        f.write('\n'.join(paths) + '\n')
    with open(os.path.join(dst, '.mailmap-split'), 'w') as f:
        f.write(MAILMAP)
    sh('git', 'filter-repo', '--quiet', '--force', '--paths-from-file', '.paths',
       '--path-rename', f'{name}/:', '--mailmap', '.mailmap-split', cwd=dst)
    for tmp in ('.paths', '.mailmap-split'):
        if os.path.exists(os.path.join(dst, tmp)):
            os.remove(os.path.join(dst, tmp))
    # old paths outside the component are history only: HEAD must be exactly the component
    want = {f[len(name) + 1:] for f in sh('git', 'ls-files', name, cwd=src, capture=True).split()}
    have = set(sh('git', 'ls-files', cwd=dst, capture=True).split())
    if want != have:
        sys.exit(f'{name}: tree differs from {name}/: extra {sorted(have - want)[:5]}, '
                 f'missing {sorted(want - have)[:5]}')
    def put(rel, text, only_if_missing=False):
        p = os.path.join(dst, rel)
        if only_if_missing and os.path.exists(p):
            return
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w') as f:
            f.write(text)
    put('CLAUDE.md', claude_md(name, d))
    put('README.md', readme(name, d), only_if_missing=True)
    put('.gitignore', '/build/\n', only_if_missing=True)
    put('.github/workflows/ci.yml', ci_yml(d))
    sh('git', 'add', '-A', cwd=dst)
    msg = (f'Start {name} as its own repository\n\nSplit from jreinaleon/ede with its history. '
           f'Adds CLAUDE.md (component documentation), README.md, .gitignore and CI on the '
           f'reusable workflow of jreinaleon/ede.\n' + (f'\n{TRAILER}\n' if TRAILER else ''))
    sh('git', '-c', 'user.name=Jose Reina Leon', '-c', 'user.email=jreinaleon@gmail.com',
       'commit', '-q', '-m', msg, cwd=dst)
    sh('git', 'branch', '-M', 'main', cwd=dst)
    n = sh('git', 'rev-list', '--count', 'HEAD', cwd=dst, capture=True).strip()
    files = len(sh('git', 'ls-files', cwd=dst, capture=True).split())
    print(f'{name}: {n} commits, {files} files', flush=True)
    if push:
        publish(dst, owner, name, d['desc'][:300])


def main():
    global TRAILER
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', required=True)
    ap.add_argument('--branch', default='HEAD')
    ap.add_argument('--work', default='ede-split')
    ap.add_argument('--only', nargs='*')
    ap.add_argument('--push', action='store_true')
    ap.add_argument('--owner', default='jreinaleon')
    ap.add_argument('--trailer', default='')
    a = ap.parse_args()
    TRAILER = a.trailer
    src = os.path.abspath(a.src)
    if sh('git', 'rev-parse', '--is-shallow-repository', cwd=src, capture=True).strip() == 'true':
        sys.exit('--src is a shallow clone: the history would be lost')
    branch = a.branch
    if branch == 'HEAD':
        branch = sh('git', 'rev-parse', '--abbrev-ref', 'HEAD', cwd=src, capture=True).strip()
    os.makedirs(a.work, exist_ok=True)
    for name, d in C.items():
        if a.only and name not in a.only:
            continue
        if not os.path.isdir(os.path.join(src, name)):
            sys.exit(f'{name}: no such directory in {src}')
        split_one(src, branch, os.path.abspath(a.work), name, d, a.push, a.owner)


if __name__ == '__main__':
    main()
