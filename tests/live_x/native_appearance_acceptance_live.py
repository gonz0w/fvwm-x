#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Observe native appearance Choice, nested preview chooser and Save/Cancel.

Uses only private preferences. No direct preview command or assistive activation
substitutes for the keyboard task. Rendering/lease tests retain their own scope.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

from live_x_harness import wait_for_predicate
from settings_preview_live import PreviewWitness
from native_control_continuity_live import (
    PROFILES, desktop_commands, digest, mapped_root_windows, menu_rows, rows, run)


def prepare(runtime, user, profile, *, build):
    worker = (build.resolve() / 'bin/fvwm-image-svg-worker')
    assert worker.is_file(), 'appearance preview needs the actual built SVG helper'
    os.environ['FVWM_IMAGE_SVG_WORKER'] = str(worker)
    palette, appearance = ('dune', 'light') if profile == 'dune-light' else ('slate', 'dark')
    # Existing legacy-state migration supplies other defaults. Fixed wallpaper
    # keeps the preview task independent of wallpaper replacement qualification.
    seed = {'palette': palette, 'appearance': appearance,
        'wallpaper_palette': palette, 'wallpaper_appearance': appearance,
        'transparency': False, 'motion': False, 'keep_wallpaper': False}
    state = user / 'desktop-state.json'
    state.write_text(json.dumps(seed) + '\n')
    state.chmod(0o600)
    (user / 'local.config').write_text('*FvwmDesktop: transparency Off\n*FvwmDesktop: motion Off\n')


def appearance_flow(*, args, profile, runtime, view, core, probe, records,
                    assistive, environment, evidence, caller, capture):
    assert assistive is not None
    evidence['inputs'][str(Path(__file__).resolve())] = digest(__file__)
    evidence['scope'] = 'native appearance keyboard Choice and nested preview Save/Cancel'
    state = runtime.root / 'user' / 'desktop-state.json'
    original = state.read_bytes()
    seed = json.loads(original)
    candidate = 'dark' if seed['appearance'] == 'light' else 'light'
    target_name = candidate.title()
    result = {'seed': seed, 'candidate': candidate, 'keys': [], 'phases': []}
    helper = Path(environment['FVWM_IMAGE_SVG_WORKER'])
    evidence['binaries'][str(helper)] = digest(helper)
    evidence['appearance_acceptance'] = result

    def bounded(label, predicate, seconds=6):
        return wait_for_predicate(label, predicate, time.monotonic() + seconds, process=core)

    def key(symbol):
        result['keys'].append(symbol)
        view.key(symbol)

    def focused(node):
        assistive.pump()
        return node.get_state_set().contains(assistive.Atspi.StateType.FOCUSED)

    def checked(node):
        assistive.pump()
        return node.get_state_set().contains(assistive.Atspi.StateType.CHECKED)

    def editor():
        window = view.wait('Desktop settings')
        bounded('appearance editor automatically focused', lambda: view.within(window))
        return assistive.wait('Desktop settings')

    witness = PreviewWitness(view.client)
    bounded('actual core-owned root published by shipped background path',
        lambda: witness.property('_XROOTPMAP_ID'))
    result['root_prerequisite'] = witness.root_state()
    result['keys'].append('Super+F12 (existing edit-settings all test binding)')
    view.chord('F12')
    tree = editor()
    controls = tree[2]
    start = next(i for i, node in enumerate(controls)
        if node.get_role() == assistive.Atspi.Role.LABEL and node.get_name() == 'Appearance mode')
    choices = []
    for node in controls[start + 1:]:
        if node.get_role() != assistive.Atspi.Role.RADIO_BUTTON:
            break
        choices.append(node)
    assert [node.get_name() for node in choices] == ['Light', 'Dark', 'Auto']
    target = next(node for node in choices if node.get_name() == target_name)
    assert not checked(target)
    for _ in range(64):
        if focused(target):
            break
        previous = [node.path for node in controls if focused(node)]
        assert len(previous) == 1, previous
        key('Tab')
        bounded('native Tab advances a real owned control', lambda:
            any(focused(node) and node.path not in previous for node in controls), 3)
    else:
        raise AssertionError('appearance Choice not reached within64 native Tab steps')
    key('space')
    bounded('native appearance Choice toggled', lambda: checked(target))
    assert state.read_bytes() == original, 'unsaved Choice wrote preferences'
    result['choice'] = {'path': target.path, 'name': target.get_name(),
        'focused': focused(target), 'checked': checked(target), 'capture': capture()}

    def preview():
        before = mapped_root_windows(view)
        record_start = len(rows(records))
        key('F5')
        bounded('real nested preview chooser mapped', lambda: mapped_root_windows(view) - before)
        chooser_rows = bounded('actual preview chooser definitions', lambda:
            menu_rows(desktop_commands(records), 'SlateSettingsPreviewChoice'))
        positions = [i for i, row in enumerate(chooser_rows)
            if row['action'].startswith('SendToModule FvwmDesktop preview-resource-editor appearance ')]
        assert len(positions) == 1 and len(chooser_rows) <= 8, chooser_rows
        key('Home')
        for _ in range(positions[0]):
            key('Down')
        key('Return')
        window = view.wait('Preview appearance')
        bounded('preview automatically owns keyboard focus', lambda: view.within(window))
        assistive.wait('Preview appearance', lambda tree: any(
            'Candidate: ' + target_name in node.get_name() for node in tree[2]))
        selected = [record['text'] for record in rows(records)[record_start:]
            if record['direction'] == 'in' and
            record['text'].startswith('preview-resource-editor appearance ')]
        assert len(selected) == 1, selected
        return {'chooser_rows': chooser_rows, 'selected_native_command': selected[0], 'window': window,
            'focus': view.focus(), 'capture': capture()}

    cancelled = preview()
    key('Escape')
    bounded('preview Cancel retires preview', lambda: view.named('Preview appearance') is None)
    editor()
    assert state.read_bytes() == original, 'Cancel changed saved preferences'
    cancelled['saved_preferences_unchanged'] = True
    result['phases'].append({'operation': 'Cancel', **cancelled})

    saved = preview()
    key('Return')
    bounded('native Save commits only candidate appearance', lambda:
        (value if (value := json.loads(state.read_text())).get('appearance') == candidate else None))
    bounded('confirmed preview retires', lambda: view.named('Preview appearance') is None)
    editor()
    after = json.loads(state.read_text())
    assert all(after[name] == value for name, value in seed.items() if name != 'appearance'), after
    result['saved'] = after
    result['phases'].append({'operation': 'Save', **saved})
    key('Escape')
    bounded('appearance editor Escape returns to original caller', lambda:
        view.named('Desktop settings') is None and view.focus() == caller)
    result['returned_focus'] = view.focus()
    evidence['checks'].extend(['native Tab/Space appearance Choice with unsaved state unchanged',
        'native F5/Home/Down/Return nested preview chooser',
        'preview Escape Cancel preserves saved state and returns editor',
        'preview Return Save commits candidate appearance only',
        'final editor Escape returns original caller'])


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--profiles', nargs='+', choices=PROFILES, default=['slate-dark'])
    parser.add_argument('--launcher', type=Path, default=Path('/usr/libexec/at-spi-bus-launcher'))
    args = parser.parse_args()
    if len(args.profiles) > 1:
        arguments = sys.argv[1:]
        start = arguments.index('--profiles')
        end = start + 1
        while end < len(arguments) and not arguments[end].startswith('--'):
            end += 1
        arguments = arguments[:start] + arguments[end:]
        for profile in args.profiles:
            result = subprocess.run([sys.executable, str(Path(__file__).resolve()),
                *arguments, '--profiles', profile], check=False)
            if result.returncode:
                return result.returncode
        return 0
    for name in ('desktop', 'worker', 'form', 'capture', 'clipboard_fixture',
                 'clipboard_capture', 'clipboard_cli', 'browser'):
        setattr(args, name, None)
    for name in ('focus_only', 'clipboard', 'choice_only', 'browser_only', 'panel_only'):
        setattr(args, name, False)
    args.atspi = True
    run(args, args.profiles[0], flow=appearance_flow,
        prepare=lambda runtime, user, profile: prepare(runtime, user, profile, build=args.build))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
