#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License, version 2 or later.
"""Qualify actual palette, overview, inspector and shipped bar AT-SPI controls.

The integration lead runs this on the owned native Linux candidate. Each profile
uses a fresh client process and the continuity harness's exact private Desktop,
core, module relay, accessibility bus, captures and cleanup. No product response
is substituted. Inspector entry uses an explicit test binding to `inspect all`;
it is not evidence of inspector menu entry. Never repair a Form's focus here.

Run once with --build BUILD --artifacts-dir NEW --profiles slate-dark dune-light
classic-large. Preserve failures; one diagnosed repair is the owner's limit.
Use --surfaces inspector bar to resume only those surfaces in a new artifact
directory; omitted surfaces receive no fresh result from that run.
Generic stale/absence/scale cases reuse their separately recorded evidence.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import time

from inspector_live import form_text, inspector_frame
from live_x_harness import wait_for_predicate
from log_echo import echo_messages
from native_control_continuity_live import (
    CALLER, PROFILES, desktop_commands, digest, mapped_root_windows, run)

PALETTE = 'Action palette'
OVERVIEW = 'Window and workspace overview'
INSPECTOR = 'Configuration inspector'
QUERY = 'continuity'
FILTER = 'font'
SURFACES = ('palette', 'overview', 'inspector', 'bar')
STATES = ('VISIBLE', 'SHOWING', 'ENABLED', 'SENSITIVE', 'FOCUSABLE',
          'FOCUSED', 'EDITABLE', 'SELECTABLE', 'SELECTED', 'CHECKED')


def has(assistive, node, state):
    assistive.pump()
    return node.get_state_set().contains(getattr(assistive.Atspi.StateType, state))


def sample(assistive, node):
    value = {'path': node.path, 'name': node.get_name(),
             'role': int(node.get_role()), 'states': {
                 state: has(assistive, node, state) for state in STATES}}
    if node.get_role() == assistive.Atspi.Role.PUSH_BUTTON:
        action = assistive.Atspi.Action
        count = action.get_n_actions(node)
        assert 0 <= count <= 1, value
        value['actions'] = [action.get_action_name(node, i) for i in range(count)]
    return value


def one(assistive, tree, role, name):
    found = [node for node in tree[2] if node.get_role() ==
             getattr(assistive.Atspi.Role, role) and node.get_name() == name]
    assert len(found) == 1, (role, name, len(found))
    return found[0]


def activate(assistive, node):
    # Actions are attempted once. Discovery retries never conceal refusal.
    assert assistive.Atspi.Action.get_n_actions(node) == 1
    assert assistive.Atspi.Action.get_action_name(node, 0)
    assert assistive.Atspi.Action.do_action(node, 0)


def snapshot(assistive, title):
    def discover():
        try:
            tree = assistive.tree(title)
            if tree is None:
                return None
            app, root, controls = tree
            expected = (assistive.Atspi.Role.FRAME if title == 'SlateBar'
                        else assistive.Atspi.Role.DIALOG)
            assert root.get_role() == expected
            value = {'bus': app.app.bus_name, 'root': sample(assistive, root),
                     'controls': [sample(assistive, node) for node in controls]}
            for node, item in zip(controls, value['controls']):
                if node.get_role() == assistive.Atspi.Role.LIST:
                    count = node.get_child_count()
                    assert 0 <= count <= 8192
                    children = [node.get_child_at_index(i) for i in range(count)]
                    if any(child is None for child in children):
                        return None
                    item['rows'] = [sample(assistive, child) for child in children]
            return value
        except assistive.GLib.Error:
            # A replaced Form may retire during discovery. Only this bounded
            # read retries; activate() and all action refusals remain assertions.
            return None
    return wait_for_predicate('assistive snapshot ' + title, discover,
                              time.monotonic() + 6)


def surface_flow(*, args, profile, runtime, view, core, probe, records,
                 assistive, environment, evidence, caller, capture):
    assert assistive is not None
    evidence['scope'] = ('actual native consumer AT-SPI actions and focus return: '
                         + ', '.join(args.surfaces))
    evidence['inputs'][str(Path(__file__).resolve())] = digest(__file__)
    buttons = (args.build / 'modules/FvwmButtons/FvwmButtons').resolve()
    evidence['binaries'][str(buttons)] = digest(buttons)
    result = {'scope': 'optional Form and named command Buttons profiles',
        'selected_surfaces': args.surfaces,
        'omitted_surfaces': [name for name in SURFACES
                             if name not in args.surfaces],
        'exclusions': ['embedded Panel/Tray controls', 'swallowed clients',
            'unnamed and noncommand Buttons records',
            'universal desktop or third-party application accessibility'],
        'reused_cases': 'generic stale, absent bus and scale evidence; not rerun',
        'surfaces': {}}
    evidence['surface_acceptance'] = result
    serial = 0

    def bounded(label, predicate, seconds=6):
        return wait_for_predicate(label, predicate, time.monotonic() + seconds,
                                  process=core)

    def opened(title):
        window = view.wait(title)
        bounded(title + ' automatically focused', lambda: view.within(window))
        evidence['focus_samples'].append({'phase': title + ' opened',
            'window': window, 'focus': view.focus(), 'caller': caller})
        return window

    def returned(title):
        bounded(title + ' closes and restores original caller', lambda:
            view.named(title) is None and view.focus() == caller)
        evidence['focus_samples'].append({'phase': title + ' returned',
            'focus': view.focus(), 'caller': caller})

    def text(node):
        return assistive.Atspi.Text.get_text(node, 0, -1)

    def type_ascii(value):
        assert value.isascii() and value.islower() and len(value) <= 32
        for character in value:
            view.key(character)

    def palette_state():
        nonlocal serial
        serial += 1
        assert serial <= 128
        token = 'surface' + str(serial)
        prefix = 'Echo FVWM_PALETTE_STATE ' + token + ' '
        probe.command('SendToModule FvwmDesktop palette-state ' + token)
        command = bounded('actual palette state ' + token, lambda:
            next((line for line in desktop_commands(records)
                  if line.startswith(prefix)), None), 3)
        state = json.loads(bytes.fromhex(command[len(prefix):]))
        return state if state.get('open') and state.get('native_ready') else None

    for surface, title, key in (('palette', PALETTE, 'a'),
                                ('overview', OVERVIEW, 'o')):
        if surface not in args.surfaces:
            continue
        assert view.focus() == caller
        view.chord(key)
        window = opened(title)
        tree = assistive.wait(title, lambda tree: any(
            node.get_role() == assistive.Atspi.Role.LIST and
            node.get_name() == 'Matches' and node.get_child_count() > 0
            for node in tree[2]))
        query = one(assistive, tree, 'TEXT', 'Query')
        assert has(assistive, query, 'EDITABLE')
        bounded(title + ' Query focused', lambda: has(assistive, query, 'FOCUSED'))
        bounded(title + ' initial publication acknowledged', palette_state)
        entry = {'entry': 'shipped Super+' + key, 'window': window,
                 'initial': snapshot(assistive, title)}
        result['surfaces'][title] = entry
        type_ascii(QUERY)
        bounded(title + ' native query text', lambda: text(query) == QUERY)
        activate(assistive, one(assistive, tree, 'PUSH_BUTTON', 'Filter (F3)'))
        tree = assistive.wait(title, lambda tree: any(
            node.get_role() == assistive.Atspi.Role.LIST and
            node.get_child_count() == 1 and
            (child := node.get_child_at_index(0)) is not None and
            child.get_name().startswith('Window: ' + CALLER)
            for node in tree[2]))
        bounded(title + ' filtered publication acknowledged', palette_state)
        listing = one(assistive, tree, 'LIST', 'Matches')
        row = listing.get_child_at_index(0)
        assert row is not None and row.get_role() == assistive.Atspi.Role.LIST_ITEM
        view.key('Tab')
        view.key('space')
        bounded(title + ' actual selected focused caller row', lambda:
            has(assistive, row, 'SELECTED') and has(assistive, row, 'FOCUSED'))
        assert has(assistive, row, 'SELECTABLE')
        entry['selected'] = snapshot(assistive, title)
        entry['capture'] = capture()
        before = len(desktop_commands(records))
        activate(assistive, one(assistive, tree, 'PUSH_BUTTON', 'Activate (Enter)'))
        returned(title)
        entry['core_activation'] = bounded(title + ' real core focus command', lambda:
            next((line for line in desktop_commands(records)[before:]
                  if line.startswith('Send_Palette ') and
                  len(line.split()) == 5 and line.split()[-2] != '-'), None))
        entry['returned_focus'] = view.focus()
        # Reopen independently to qualify the native Escape path as well.
        view.chord(key)
        opened(title)
        view.key('Escape')
        returned(title)
        entry['escape_returned_focus'] = view.focus()
        evidence['checks'].append(title + ': names, roles, query, selected/focused '
            'caller row, real assistive activation/core outcome and Escape return')

    if 'inspector' in args.surfaces:
        # This binding invokes the existing command. It makes no menu-entry claim.
        probe.command('Key F9 A 4 SendToModule FvwmDesktop inspect all')
        view.chord('F9')
        opened(INSPECTOR)

        def inspection_page(filter_value, previous=None):
            lines = probe.snapshot()
            frame = inspector_frame(lines)
            rendered = form_text(lines)
            expected = 'Snapshot scope: all; filter: ' + filter_value
            if (frame and frame != previous and expected in rendered and
                    'Separate point-in-time observations;' in rendered):
                return {'frame': frame, 'lines': lines, 'rendered': rendered}
            return None

        first = bounded('completed initial native inspector result',
                        lambda: inspection_page(''), 10)
        tree = assistive.wait(INSPECTOR)
        field = one(assistive, tree, 'TEXT', 'Filter')
        assert has(assistive, field, 'EDITABLE')
        choices = [node for node in tree[2]
                   if node.get_role() == assistive.Atspi.Role.RADIO_BUTTON]
        assert {node.get_name() for node in choices} == {
            'All', 'Settings', 'Theme', 'Bindings', 'Layout', 'Sources', 'Commands'}
        assert [node.get_name() for node in choices
                if has(assistive, node, 'CHECKED')] == ['All']
        entry = {'entry': 'test-owned Super+F9 invokes existing inspect all',
                 'initial_result': first, 'initial': snapshot(assistive, INSPECTOR)}
        result['surfaces'][INSPECTOR] = entry

        def focused_control(previous=None):
            def changed(tree):
                focused = [node for node in tree[2]
                           if has(assistive, node, 'FOCUSED')]
                return len(focused) == 1 and focused[0].path != previous

            current = assistive.wait(INSPECTOR, changed)
            focused = [node for node in current[2]
                       if has(assistive, node, 'FOCUSED')]
            assert len(focused) == 1
            return focused[0]

        focused = focused_control()
        entry['initial_focused'] = sample(assistive, focused)
        entry['filter_traversal'] = []
        assert focused.get_role() == assistive.Atspi.Role.RADIO_BUTTON
        assert focused.get_name() == 'All' and has(assistive, focused, 'CHECKED')
        # Choice and Input controls share native source-order Tab traversal. Observe
        # every actual focus transition instead of repairing focus on the Input.
        for step in range(16):
            if focused.path == field.path:
                break
            previous = focused.path
            view.key('Tab')
            focused = focused_control(previous)
            entry['filter_traversal'].append({'key': 'Tab', 'step': step + 1,
                'previous': previous, 'focused': sample(assistive, focused)})
        assert focused.path == field.path and has(assistive, field, 'FOCUSED')
        type_ascii(FILTER)
        bounded('inspector native Filter text', lambda: text(field) == FILTER)
        activate(assistive, one(assistive, tree, 'PUSH_BUTTON', 'Apply'))
        entry['applied_result'] = bounded('completed new filtered native inspector result',
            lambda: inspection_page(FILTER, first['frame']), 10)
        tree = assistive.wait(INSPECTOR, lambda tree: any(
            node.get_role() == assistive.Atspi.Role.TEXT and
            node.get_name() == 'Filter' and text(node) == FILTER for node in tree[2]))
        opened(INSPECTOR)
        entry['applied'] = snapshot(assistive, INSPECTOR)
        entry['capture'] = capture()
        view.key('Escape')
        returned(INSPECTOR)
        entry['returned_focus'] = view.focus()
        evidence['checks'].append('inspector initial checked Choice focus and '
            'native Tab traversal to editable Filter; real Apply produces new '
            'completed filtered snapshot; Escape return')

    if 'bar' in args.surfaces:
        view.chord('F6')
        tree = assistive.wait('SlateBar')
        bar = opened('SlateBar')

        def keyboard_status():
            path = core.log_path.with_name('core-debug.log')

            def messages():
                return [line for line in echo_messages(path.read_text())
                        if line.startswith('FVWM_BUTTONS_KEYBOARD_STATUS ')]

            before = len(messages())
            probe.command('SendToModule SlateBar KeyboardStatus')
            line = bounded('shipped bar native keyboard status', lambda:
                (values[-1] if len(values := messages()) > before else None), 3)
            fields = line.split()
            assert len(fields) == 10 and all(v.isdigit() for v in fields[1:])
            return [int(value) for value in fields[1:]]

        status = keyboard_status()
        assert status[1] == 1 and status[2] == 1 and status[8] == view.focus()
        applications = one(assistive, tree, 'PUSH_BUTTON', 'Applications')
        bounded('shipped Applications actually focused', lambda:
                has(assistive, applications, 'FOCUSED'))
        names = {node.get_name() for node in tree[2]}
        assert {'Applications', 'Windows', '1', '2', '3', '4'} <= names, names
        assert all(node.get_role() == assistive.Atspi.Role.PUSH_BUTTON and
                   node.get_name() for node in tree[2])
        for node in tree[2]:
            if has(assistive, node, 'ENABLED'):
                assert has(assistive, node, 'FOCUSABLE'), node.get_name()
        assert has(assistive, applications, 'ENABLED')
        entry = {'entry': 'shipped Super+F6', 'keyboard_status': status,
            'focused': snapshot(assistive, 'SlateBar'),
            'capture': capture(), 'disabled_controls': [sample(assistive, node)
                for node in tree[2] if not has(assistive, node, 'ENABLED')]}
        result['surfaces']['SlateBar'] = entry
        # The shipped disabled button titled Tray is a command record, distinct
        # from embedded b_Tray records excluded by the optional Buttons profile.
        before = mapped_root_windows(view)
        activate(assistive, applications)
        entry['mapped_menu_windows'] = sorted(bounded('assistive Applications opens '
            'real native menu', lambda: mapped_root_windows(view) - before))
        view.key('Escape')
        bounded('Applications Escape returns to bar', lambda:
            not (mapped_root_windows(view) - before) and view.within(bar))
        view.key('Escape')
        bounded('bar Escape returns original caller', lambda: view.focus() == caller)
        entry['returned_focus'] = view.focus()
        evidence['checks'].append('shipped bar named command roles and keyboard '
            'enabled/focused states; real assistive Applications menu; '
            'two Escape caller return')


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--profiles', nargs='+', choices=PROFILES,
                        default=list(PROFILES))
    parser.add_argument('--surfaces', nargs='+', choices=SURFACES,
                        default=list(SURFACES))
    for option in ('desktop', 'worker', 'form', 'capture'):
        parser.add_argument('--' + option, type=Path)
    parser.add_argument('--launcher', type=Path,
                        default=Path('/usr/libexec/at-spi-bus-launcher'))
    parser.set_defaults(atspi=True, clipboard=False, browser_only=False,
                        panel_only=False, focus_only=False)
    args = parser.parse_args()
    if len(args.profiles) > 1:
        arguments = sys.argv[1:]
        if '--profiles' in arguments:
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
    run(args, args.profiles[0], flow=surface_flow)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
