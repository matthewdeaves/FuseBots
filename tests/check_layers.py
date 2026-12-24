#!/usr/bin/env python3
"""Fails when a source file reaches, directly or through a header, something its layer may not use.

The layers are described in notes/architecture.md. A source file that is in no layer is an error, so a new file has to be
given a place. Usage: check_layers.py [REPO]
"""
import os
import re
import sys

TOOLBOX = {
    'Carbon/Carbon.h', 'Quickdraw.h', 'QDOffscreen.h', 'Windows.h', 'Events.h', 'Fonts.h', 'Menus.h', 'TextEdit.h',
    'Dialogs.h', 'Memory.h', 'Resources.h', 'ToolUtils.h', 'OSUtils.h', 'Sound.h', 'Gestalt.h', 'Files.h', 'mac_shim.h',
}
SDL = {'SDL2/SDL.h', 'SDL.h', 'sdl_backend.h'}
PLATFORM_IF = re.compile(r'^\s*#\s*(?:if|ifdef|ifndef|elif)\b.*\b(BT_CARBON|BT_POSIX|BT_SDL|__APPLE__|PT_PLATFORM\w*|TARGET_API\w*)')

# layer: (source files, headers it must never reach, may it test for a platform)
LAYERS = {
    'rules': (
        ['bot', 'movement', 'net_wire', 'raycast', 'round', 'session', 'tilemap'],
        TOOLBOX | SDL | {'peertalk.h', 'clog.h', 'net.h', 'game.h', 'app.h', 'renderer.h', 'input.h', 'sound.h', 'screens.h', 'stdio.h',
                         'stdlib.h', 'time.h',
                         'artdefs.h', 'anim.h'},
        False),
    'network': (
        ['net'],
        SDL | {'renderer.h', 'input.h', 'sound.h', 'screens.h'},
        True),
    'screens': (
        ['anim', 'screens', 'screen_menu', 'screen_lobby', 'screen_loading', 'screen_game', 'screen_score', 'profile'],
        TOOLBOX | SDL | {'peertalk.h', 'game.h'},
        False),
    'backends': (
        ['renderer', 'renderer_sdl', 'input', 'input_sdl', 'sound_mac', 'sound_sdl', 'mac_shim', 'platform_posix', 'assets_sdl',
         'shot_sdl', 'blit1', 'blit8', 'fullscreen', 'frameplan', 'dirty', 'panel', 'sndres'],
        {'peertalk.h', 'net.h'},
        True),
    'main': (['main', 'main_posix', 'bench', 'matchstat'], {'peertalk.h'}, True),
}
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)


def includes(path):
    with open(path, encoding='utf-8', errors='replace') as f:
        return INCLUDE.findall(f.read())


def reach(root, path):
    """Every header reachable from path, with the chain that reaches it."""
    seen, todo = {}, [(path, [])]
    while todo:
        cur, chain = todo.pop()
        for name in includes(cur):
            if name in seen:
                continue
            seen[name] = chain + [name]
            for folder in ('include', 'src'):
                inner = os.path.join(root, folder, name)
                if os.path.exists(inner):
                    todo.append((inner, seen[name]))
                    break
    return seen


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    layer_of = {name: layer for layer, (files, _, _) in LAYERS.items() for name in files}
    errors = []
    for entry in sorted(os.listdir(os.path.join(root, 'src'))):
        if not entry.endswith('.c'):
            continue
        layer = layer_of.get(entry[:-2])
        if layer is None:
            errors.append('src/%s: in no layer; add it to tests/check_layers.py and notes/architecture.md' % entry)
            continue
        _, banned, platform_ok = LAYERS[layer]
        path = os.path.join(root, 'src', entry)
        for header, chain in sorted(reach(root, path).items()):
            if header in banned:
                errors.append('src/%s (%s) must not use %s: %s' % (entry, layer, header, ' -> '.join(chain)))
        if not platform_ok:
            with open(path, encoding='utf-8', errors='replace') as f:
                for number, line in enumerate(f, 1):
                    if PLATFORM_IF.match(line):
                        errors.append('src/%s:%d (%s) must not test for a platform' % (entry, number, layer))
    for error in errors:
        print(error)
    print('layers: %s' % ('%d problem(s)' % len(errors) if errors else 'ok'))
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
