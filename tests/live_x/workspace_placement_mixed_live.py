#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, version 2 or later.
"""Observe workspace placement on an owned two-output Xorg dummy server."""

import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import shlex
import shutil
import signal
import sys
import tempfile
import time

from action_palette_live import PROFILES, run
from geometry_transition_live import SizeHints
from live_x_harness import (HarnessError, run_required_xrandr, start_xorg_dummy,
    wait_for_authoritative_state, wait_for_predicate, wait_for_randr)
from native_layout_live import process_sample
from workspace_tools_live import MessageEvent, fixture_records, replies, stop_clients


LEFT, RIGHT = 'DUMMY0', 'DUMMY1'
OVERVIEW = 'Window and workspace overview'
SCRATCH = 'Mixed scratchpad client'
STRUT = 56


def output_setup(width_mm, height_mm):
    return ['--output', RIGHT, '--mode', '1280x1024', '--pos', '1920x0',
        '--set', 'WIDTH_MM', str(width_mm), '--set', 'HEIGHT_MM', str(height_mm),
        '--fb', '3200x1080', '--fbmm', '846x286']


def server_state(runtime, display, label, primary, right_mm):
    def wanted(state):
        monitors = state['monitors']
        names = {LEFT} if right_mm is None else {LEFT, RIGHT}
        return (set(monitors) == names and monitors[primary]['primary'] and
            (right_mm is None or monitors[RIGHT]['mm_width'] == right_mm))
    return wait_for_authoritative_state(runtime, display, label, wanted,
        time.monotonic() + 8, label)


def start_display(runtime, evidence, config):
    evidence['scope'] = 'Owned Xorg dummy outputs, actual RandR changes and X geometry'
    evidence['operations'] = []
    evidence['source_sha256']['tests/live_x/workspace_placement_mixed_live.py'] = (
        hashlib.sha256(Path(__file__).read_bytes()).hexdigest())
    evidence['xorg_config'] = dict(path=str(config),
        sha256=hashlib.sha256(config.read_bytes()).hexdigest())
    _, display = start_xorg_dummy(runtime, config, time.monotonic() + 10)
    wait_for_randr(runtime, display, time.monotonic() + 10)
    run_required_xrandr(runtime, display, ['--addmode', RIGHT, '1280x1024'],
        'add-secondary-mode', evidence['operations'])
    run_required_xrandr(runtime, display,
        ['--output', LEFT, '--mode', '1920x1080', '--pos', '0x0', '--primary',
         '--set', 'WIDTH_MM', '508', '--set', 'HEIGHT_MM', '286'] +
        output_setup(169, 135), 'mixed-scale-baseline', evidence['operations'])
    evidence['initial_randr'] = server_state(runtime, display, 'initial-randr', LEFT, 169)
    return display


def frame_rect(client, window):
    current = window
    for _ in range(8):
        parent = client.parent(current)
        if parent == client.root:
            if current == window:
                return None
            return dict(zip(('x', 'y', 'width', 'height'), client.geometry(current)))
        current = parent
    raise AssertionError('fixture frame ancestry exceeds bound')


def contains(area, rect):
    return (area['x'] <= rect['x'] and area['y'] <= rect['y'] and
        rect['x'] + rect['width'] <= area['x'] + area['width'] and
        rect['y'] + rect['height'] <= area['y'] + area['height'])


def client_size(client, window):
    return client.geometry(window)[2:]


def scene(**s):
    runtime, evidence, probe, core, client, view = (s[key] for key in (
        'runtime', 'evidence', 'probe', 'core', 'client', 'view'))
    display = evidence['display']
    cases = evidence['cases'] = {}
    observations = evidence['observations'] = {}
    launched = runtime.root / 'mixed-scratchpad.jsonl'
    deadline = time.monotonic() + 130

    def wait(label, predicate, seconds=8):
        return wait_for_predicate(label, predicate,
            min(deadline, time.monotonic() + seconds), process=core)

    def mutate(label, arguments):
        run_required_xrandr(runtime, display, arguments, label, evidence['operations'])

    def commit(label, primary, quarters, after=0):
        def observed():
            t = probe.query('topology', limit=8).get('result', {}).get('topology')
            w = probe.query('workspaces', limit=8).get('result')
            if t is None or w is None:
                return None
            monitors = {m['name']: m for m in t['monitors']}
            # The workspace query includes cached rows for disabled monitors.
            work = {m['name']: m for m in w['monitors'] if m['name'] in monitors}
            epoch = int(t['epoch'], 16)
            sample = dict(epoch=epoch, monitors=monitors, workspaces=work)
            observations[label] = sample
            if (epoch <= after or set(monitors) != set(quarters) or
                    set(work) != set(quarters) or not monitors[primary]['primary'] or
                    any(work[name]['scale_quarters'] != scale
                        for name, scale in quarters.items())):
                return None
            return sample
        return wait('committed ' + label, observed)

    def measure(windows):
        return [dict(frame=frame_rect(client, w), client=client_size(client, w))
                for w in windows]

    def make_window(title, x, y, hints=None, transient_for=None):
        window = client.x.XCreateSimpleWindow(client.display, client.root,
            x, y, 390, 180, 0, 0, 0x324452)
        assert window
        s['windows'].append(window)
        client.x.XStoreName(client.display, window, title.encode())
        if hints is not None:
            client.x.XSetWMNormalHints(client.display, window, C.byref(hints))
        if transient_for is not None:
            client.x.XSetTransientForHint.argtypes = [C.c_void_p, C.c_ulong, C.c_ulong]
            client.x.XSetTransientForHint(client.display, window, transient_for)
        client.x.XMapWindow(client.display, window)
        client.x.XSync(client.display, 0)
        wait('managed ' + title, lambda: frame_rect(client, window))
        return window

    def retire(window):
        client.x.XDestroyWindow(client.display, window)
        client.x.XSync(client.display, 0)
        s['windows'].remove(window)

    def move(window, x, y):
        probe.command('WindowId %d Move %dp %dp ewmhiwa' % (window, x, y))
        return wait('exact explicit fixture move', lambda: (r if
            (r := frame_rect(client, window)) and (r['x'], r['y']) == (x, y) else None))

    def install_strut():
        probe.command('Style WorkspaceFixtureStrut Sticky, NoTitle, BorderWidth 0, HandleWidth 0, EWMHUseStrutHints')
        x, d = client.x, client.display
        x.XInternAtom.argtypes = [C.c_void_p, C.c_char_p, C.c_int]
        x.XInternAtom.restype = C.c_ulong
        x.XChangeProperty.argtypes = [C.c_void_p, C.c_ulong, C.c_ulong,
            C.c_ulong, C.c_int, C.c_int, C.c_void_p, C.c_int]
        x.XChangeProperty.restype = C.c_int
        window = x.XCreateSimpleWindow(d, client.root, 0, 0, 1920, STRUT,
            0, 0, 0x445566)
        assert window
        s['windows'].append(window)
        x.XStoreName(d, window, b'WorkspaceFixtureStrut')

        def property_(name, kind, values):
            data = (C.c_ulong * len(values))(*values)
            assert x.XChangeProperty(d, window, x.XInternAtom(d, name, 0),
                kind, 32, 0, C.cast(data, C.c_void_p), len(values))

        property_(b'_NET_WM_WINDOW_TYPE', 4,
            [x.XInternAtom(d, b'_NET_WM_WINDOW_TYPE_DOCK', 0)])
        property_(b'_NET_WM_STRUT', 6, [0, 0, STRUT, 0])
        property_(b'_NET_WM_STRUT_PARTIAL', 6,
            [0, 0, STRUT, 0, 0, 0, 0, 0, 0, 1919, 0, 0])
        x.XMapWindow(d, window)
        x.XSync(d, 0)

    def scratch_reply(after, **wanted):
        return wait('actual mixed scratchpad reply', lambda: next((r for r in
            reversed(replies(s['native'])) if r['name'] == 'mixed' and r['time'] >= after
            and all(r.get(key) == value for key, value in wanted.items())), None))

    def overview_refresh(previous=None):
        if previous is None:
            probe.command('SendToModule FvwmDesktop overview')

        def ready():
            result = probe.diagnostic()
            if (not result['open'] or not result['native_ready'] or
                    result['states'][:2] != ['observed', 'observed']):
                return None
            binding = result['binding']
            if (binding['in_flight'] or binding['pending'] or
                    (previous is not None and
                     binding['published'] <= previous['binding']['published'])):
                return None
            assert result['view']['mode'] == 'overview' and result['counts'][2:] == [0, 0]
            return result
        result = wait('overview publishes current topology', ready, 12)
        if previous is not None:
            assert result['view']['token'] == previous['view']['token']
            delta = {key: result['binding'][key] - previous['binding'][key]
                     for key in ('invalidations', 'started', 'published', 'rejected')}
            assert 0 < delta['published'] <= delta['started'] <= delta['invalidations'], delta
            assert delta['started'] == delta['published'] + delta['rejected'], delta
            # The prior run started at most 11 refreshes per transition.
            # Allow scheduling variation while detecting a refresh storm.
            assert delta['started'] <= 32, delta
            observations.setdefault('overview_refresh_work', []).append(delta)
        return result

    def overview_processes():
        pids = {'core': core.process.pid}
        records = [json.loads(path.read_text())
                   for path in s['native'].glob('module-*.json')]
        for record in sorted(records, key=lambda item: item['started']):
            executable = Path(record['real']).name
            if executable == 'FvwmDesktop':
                pids['desktop'] = record['child']
            elif executable == 'FvwmForm' and 'SlatePaletteForm' in record['arguments']:
                pids['form'] = record['child']
        assert pids.keys() == {'core', 'desktop', 'form'}, pids
        return {role: process_sample(pid) for role, pid in pids.items()}

    def verify_resources(before):
        after = overview_processes()
        limits = dict(cpu_seconds_per_process=1.0, peak_growth_kib_per_process=16384)
        evidence['overview_resources'] = dict(before=before, after=after, limits=limits)
        for role, start in before.items():
            end = after[role]
            assert end['pid'] == start['pid'], (role, start, end)
            hz = start['clock_ticks_per_second']
            assert hz == end['clock_ticks_per_second']
            cpu = (end['cpu_ticks'] - start['cpu_ticks']) / hz
            growth = end['high_water_kib'] - start['high_water_kib']
            evidence['overview_resources'].setdefault('deltas', {})[role] = dict(
                cpu_seconds=cpu, peak_growth_kib=growth)
            assert 0 <= cpu <= limits['cpu_seconds_per_process'], (role, cpu)
            assert 0 <= growth <= limits['peak_growth_kib_per_process'], (role, growth)

    def verify_roles(topology, overview):
        inventory = probe.inventory()
        probe.release()
        desktops = [r for r in inventory['rows'] if r['kind'] == 'desktop']
        expected = {str(int(m['name_atom'])): {str(int(o)) for o in m['outputs']}
                    for m in topology['monitors'].values()}
        assert {r['monitor_role'] for r in desktops} == set(expected), (desktops, expected)
        assert all(r['monitor_output'] in expected[r['monitor_role']]
                   for r in desktops), (desktops, expected)
        assert overview['counts'][1] == len(desktops), (overview, desktops)
        return desktops

    def positioned(windows, area, changed_from=None, samples=None):
        def observed():
            result = measure(windows)
            if samples is not None:
                samples['last'] = result
            if result == changed_from:
                return None
            return result if all(contains(area, row['frame']) for row in result) else None
        return wait('windows within destination work area', observed)

    def restore(name, applied, skipped, fallback=False):
        log_offset = core.log_path.stat().st_size
        probe.command('WorkspaceDock Restore ' + name)
        suffix = ', primary fallback' if fallback else ''
        expected = ('WorkspaceDock: restored %s (%d applied, %d skipped%s)' %
            (name, applied, skipped, suffix))

        def reported():
            with core.log_path.open('rb') as stream:
                stream.seek(log_offset)
                text = stream.read(65536).decode(errors='replace')
            observations['last_dock_report'] = text
            return next((line for line in text.splitlines() if expected in line), None)
        return wait('reported docking outcome for ' + name, reported)

    try:
        # Remove the shared harness's four sample windows so layout membership
        # is independently known. Keep the existing desktop and observer.
        for window in s['windows'][:]:
            retire(window)
        probe.command('DesktopConfiguration per-monitor')
        view.pointer.motion(500, 400)
        probe.command('GotoDesk 0 0', 'GotoPage 0 0')
        install_strut()
        initial = commit('initial-topology', LEFT, {LEFT: 4, RIGHT: 8})
        assert initial['monitors'][RIGHT]['geometry']['x'] == 1920
        def reserved():
            reply = probe.query('workspaces', limit=8)['result']
            row = next(m for m in reply['monitors'] if m['name'] == LEFT)
            area = row['dynamic_work_area']
            return area if row['desk'] == 0 and area and area['y'] >= STRUT else None
        area = wait('primary desk work area includes actual strut', reserved)
        observations['reserved_primary_area'] = area

        if s['args'].layout_only:
            core_before = process_sample(core.process.pid)
            probe.command('OpaqueMoveSize unlimited',
                'Style "Layout snap client" EdgeMoveDelay 0, '
                'FPAllowFocusClickFunction, FPAllowRaiseClickFunction',
                'AddToFunc WorkspaceFixtureSnap I ThisWindow (Desk 0) '
                'WindowStyle SnapAttraction 16 None ScreenWindows, SnapGrid 1 32',
                'AddToFunc WorkspaceFixtureSnap I TestRc (NoMatch) '
                'WindowStyle SnapAttraction 0, SnapGrid 1 1',
                'AddToFunc WorkspaceFixtureSnap I UpdateStyles',
                'Key F7 W N Move',
                'Key F6 A N WorkspaceLayout columns')

            def drag(window, expected):
                frame = move(window, 200, 224)
                original_size = client_size(client, window)
                # Apply the desk-dependent style in the selected window
                # context before exercising the ordinary title-bar binding.
                probe.command('WindowId %d WorkspaceFixtureSnap' % window,
                              'WindowId %d Focus' % window)
                view.pointer.motion(frame['x'] + frame['width']//2,
                    frame['y'] + frame['height']//2)
                start = time.monotonic()
                view.key('F7')
                try:
                    wait('interactive snap move grab', view.pointer.grabbed)
                    x, y, _ = view.pointer.position()
                    view.pointer.motion(x + 7 - frame['x'], y + 387 - frame['y'])

                    def moved():
                        actual = frame_rect(client, window)
                        observations['last_snap_frame'] = actual
                        return actual if actual and (actual['x'], actual['y']) == expected else None

                    result = wait('interactive move reaches desk snap position', moved)
                finally:
                    view.key('Return')
                wait('pointer move releases grab', lambda: not view.pointer.grabbed())
                assert frame_rect(client, window) == result
                assert client_size(client, window) == original_size
                return dict(before=frame, after=result,
                    elapsed_ms=(time.monotonic() - start) * 1000)

            snap = make_window('Layout snap client', 200, 224)
            snapped = drag(snap, (0, 384))
            probe.command('WindowId %d MoveToDesk 0 1' % snap, 'GotoDesk 0 1')
            unsnapped = drag(snap, (7, 387))
            observations['pointer_snap'] = dict(desk_zero=snapped, desk_one=unsnapped)
            cases['interactive_screen_and_grid_snap_preserve_client_pixels'] = True
            retire(snap)
            probe.command('GotoDesk 0 0')

        hint = SizeHints(flags=(1 << 4) | (1 << 6) | (1 << 8),
            min_width=83, min_height=61, width_inc=11, height_inc=7,
            base_width=83, base_height=61)
        layout = [make_window('Mixed layout hints', 130, 160, hint),
                  make_window('Mixed layout peer', 680, 180),
                  make_window('Mixed layout third', 1180, 200)]
        for i, window in enumerate(layout):
            move(window, 130 + 500*i, 160 + 40*i)
        if s['args'].layout_only:
            transient = make_window('Layout excluded transient', 230, 420,
                transient_for=layout[0])
            sticky = make_window('Layout excluded sticky', 690, 430)
            probe.command('WindowId %d Stick on' % sticky)
            fullscreen = make_window('Layout excluded fullscreen', 820, 445)
            event = MessageEvent()
            event.message.type, event.message.display = 33, client.display
            event.message.window = fullscreen
            event.message.message_type = client.x.XInternAtom(client.display, b'_NET_WM_STATE', 0)
            event.message.format = 32
            atom = client.x.XInternAtom(client.display, b'_NET_WM_STATE_FULLSCREEN', 0)
            event.message.data.longs[:] = [1, atom, 0, 1, 0]
            client.x.XSendEvent.argtypes = [C.c_void_p, C.c_ulong, C.c_int,
                                           C.c_long, C.POINTER(MessageEvent)]
            assert client.x.XSendEvent(client.display, client.root, 0,
                                       (1 << 19) | (1 << 20), C.byref(event))
            client.x.XSync(client.display, 0)
            wait('client enters fullscreen on primary output', lambda:
                client_size(client, fullscreen) == (1920, 1080))
            excluded = [transient, sticky, fullscreen]
            excluded_before = measure(excluded)
        before = measure(layout)
        samples = observations['columns_attempt'] = dict(before=before)
        view.pointer.motion(500, 400)
        if s['args'].layout_only:
            started = time.monotonic()
            view.key('F6')
        else:
            samples['command'] = probe.command('WorkspaceLayout columns')
        try:
            columns = positioned(layout, area, changed_from=before, samples=samples)
        except HarnessError:
            try:
                s['capture']('workspace-placement-columns-failure.png')
            except Exception as error:
                samples['capture_error'] = str(error)
            raise
        if s['args'].layout_only:
            samples['keyboard_elapsed_ms'] = (time.monotonic() - started) * 1000
            assert measure(excluded) == excluded_before
            observations['layout_exclusions'] = excluded_before
        ordered = sorted((r['frame'] for r in columns), key=lambda r: r['x'])
        for i, rect in enumerate(ordered):
            left, right = (area['width']*i//3, area['width']*(i+1)//3)
            assert contains(dict(x=area['x']+left, y=area['y'],
                width=right-left, height=area['height']), rect), columns
        width, height = columns[0]['client']
        assert (width - 83) % 11 == 0 and (height - 61) % 7 == 0, columns[0]
        assert columns[0]['client'] != before[0]['client']
        cases['columns_respect_work_area_and_size_hints'] = True

        # Restore the exact tiled coordinates after an intervening user move.
        # Coordinate equality alone must not restore this window's old shape.
        owned = columns[0]['frame']
        moved = move(layout[0], owned['x']+23, owned['y'])
        assert moved != owned
        move(layout[0], owned['x'], owned['y'])
        assert measure(layout)[0] == columns[0]
        probe.command('WorkspaceLayout floating')
        floated = [columns[0], *before[1:]]
        wait('floating restores only still-owned windows', lambda: measure(layout) == floated)
        cases['layout_restore_preserves_newer_away_and_back_move'] = True

        probe.command('WorkspaceLayout master-stack')
        master = positioned(layout, area, changed_from=floated)
        split_x = area['x'] + (area['width']+1)//2
        split_y = area['y'] + (area['height']+1)//2
        right = sorted((r['frame'] for r in master if r['frame']['x'] >= split_x),
            key=lambda r: r['y'])
        assert len(right) == 2 and right[0]['y'] < split_y <= right[1]['y'], master
        if s['args'].layout_only:
            assert measure(excluded) == excluded_before
            for window in excluded:
                retire(window)
            if not s['args'].no_screenshot:
                s['capture']('workspace-layout-master-stack.png')
        probe.command('WorkspaceLayout floating')
        wait('floating restores the master-stack baseline', lambda: measure(layout) == floated)
        observations['layout'] = dict(original=before, columns=columns,
            manual_away=moved, floating=floated, master_stack=master)
        cases['master_stack_and_owned_floating_restore'] = True
        if s['args'].layout_only:
            probe.command('WorkspaceLayout columns')
            positioned(layout, area, changed_from=floated)
            retire(layout.pop())
            probe.command('WorkspaceLayout floating')
            wait('survivors restore after destruction', lambda: measure(layout) == floated[:2])
            probe.command('WorkspaceLayout columns')
            positioned(layout, area, changed_from=floated[:2])
            mutate('unplug-with-active-layout', ['--output', RIGHT, '--off',
                '--fb', '1920x1080'])
            commit('single-output-with-active-layout', LEFT, {LEFT: 4}, initial['epoch'])
            view.pointer.motion(500, 400)
            after_topology = measure(layout)
            probe.command('WorkspaceLayout floating')
            assert measure(layout) == after_topology
            cases['layout_releases_destroyed_and_topology_stale_ownership'] = True
            core_after = process_sample(core.process.pid)
            observations['layout_resources'] = dict(before=core_before, after=core_after,
                cpu_seconds=(core_after['cpu_ticks'] - core_before['cpu_ticks']) /
                    core_before['clock_ticks_per_second'],
                peak_growth_kib=core_after['high_water_kib'] - core_before['high_water_kib'])
            return
        for window in layout:
            retire(window)

        dock = [make_window('Mixed dock manual', 140, 170),
                make_window('Mixed dock untouched', 700, 210),
                make_window('Mixed dock retired', 1230, 250)]
        for i, window in enumerate(dock):
            move(window, 140 + 520*i, 170 + 40*i)
        dock_before = measure(dock)
        right_area = initial['workspaces'][RIGHT]['dynamic_work_area']
        assert right_area is not None and right_area['x'] >= 1920
        probe.command('WorkspaceDock Capture connected DUMMY1')
        connected_report = restore('connected', 3, 0)
        connected = positioned(dock, right_area)
        assert [r['client'] for r in connected] == [r['client'] for r in dock_before]
        observations['connected_dock'] = dict(source=dock_before, destination=connected,
            report=connected_report)
        cases['connected_docking_preserves_client_pixels'] = True
        for window, original in zip(dock, dock_before):
            move(window, original['frame']['x'], original['frame']['y'])
        view.pointer.motion(500, 400)
        probe.command('WorkspaceDock Capture travel DUMMY1')

        # Launch the scratchpad after capture so its window is outside the dock
        # profile. Observe the same allocation on both sides of the topology change.
        scratch_helper = Path(__file__).with_name('workspace_tools_live.py').resolve()
        argv = [sys.executable, str(scratch_helper), '--client', '--record', str(launched),
            '--class', 'MixedScratch', '--instance', 'mixed', '--title', SCRATCH]
        local = s['user'] / 'local.config'
        local.write_text(local.read_text() + '\n*FvwmDesktop: Scratchpad ' +
            shlex.join(['mixed', 'MixedScratch', 'mixed', *argv]) + '\n')
        installed = time.monotonic()
        probe.command('Read ' + shlex.quote(str(local)), 'KillModule FvwmDesktop',
            'Module FvwmDesktop')
        scratch_reply(installed, state='unmatched')
        view.pointer.motion(2200, 350)
        launch_at = time.monotonic()
        probe.command('SendToModule FvwmDesktop scratchpad mixed')
        grant = scratch_reply(launch_at, action='launch')
        scratch_reply(launch_at, state='claimed')
        scratch = view.wait(SCRATCH)
        scratch_size = client_size(client, scratch)
        scratch_first = positioned([scratch], right_area)[0]
        hide_at = time.monotonic()
        probe.command('SendToModule FvwmDesktop scratchpad mixed')
        scratch_reply(hide_at, action='dismissed')
        wait('secondary scratchpad is hidden', lambda: not view.named(SCRATCH))

        native_initial = overview_refresh()
        if s['args'].check_resources:
            before_resources = overview_processes()
        observations['overview_initial'] = dict(native=native_initial,
            desktops=verify_roles(initial, native_initial))
        stale = probe.inventory()
        source_row = next(r for r in stale['rows'] if r['label'] == 'Mixed dock manual')
        role = str(int(initial['monitors'][RIGHT]['name_atom']))
        destination = next(r for r in stale['rows'] if r['kind'] == 'desktop' and
            r['monitor_role'] == role)
        mutate('secondary-primary-and-144dpi', ['--output', RIGHT, '--primary',
            '--set', 'WIDTH_MM', '226', '--set', 'HEIGHT_MM', '181'])
        evidence['scaled_randr'] = server_state(runtime, display, 'scaled-randr', RIGHT, 226)
        changed = commit('scaled-secondary', RIGHT, {LEFT: 4, RIGHT: 6}, initial['epoch'])
        refused = probe.exchange('Send_Palette', stale['generation'], str(source_row['index']),
            'move', str(destination['index']), '0', '0')
        assert refused.get('error', {}).get('code') in (
            'stale_topology', 'stale_placement', 'stale_generation'), refused
        probe.release()
        native_changed = overview_refresh(native_initial)
        observations['stale_overview_action'] = dict(refusal=refused,
            desktops=verify_roles(changed, native_changed), native_before=native_initial,
            native_after=native_changed)
        cases['scale_and_primary_change_refuses_stale_overview_move'] = True

        mutate('disable-secondary', ['--output', LEFT, '--primary', '--output', RIGHT,
            '--off', '--fb', '1920x1080'])
        evidence['disabled_randr'] = server_state(runtime, display, 'disabled-randr', LEFT, None)
        disabled = commit('disabled-secondary', LEFT, {LEFT: 4}, changed['epoch'])
        native_disabled = overview_refresh(native_changed)
        observations['overview_single_output'] = dict(native=native_disabled,
            desktops=verify_roles(disabled, native_disabled))
        cases['overview_refresh_tracks_remaining_committed_role'] = True

        left_area = disabled['workspaces'][LEFT]['dynamic_work_area']
        assert left_area is not None and left_area['y'] >= STRUT
        before_fallback = measure(dock)
        reported = restore('travel', 3, 0, fallback=True)
        fallback = positioned(dock, left_area)
        observations['docking_fallback'] = dict(message=reported, before=before_fallback,
            windows=fallback, area=left_area)
        assert [r['client'] for r in fallback] == [r['client'] for r in before_fallback]
        cases['missing_connector_reports_reachable_fallback'] = True

        view.pointer.motion(500, 400)
        summon_at = time.monotonic()
        probe.command('SendToModule FvwmDesktop scratchpad mixed')
        summoned = scratch_reply(summon_at, action='summoned')
        assert view.wait(SCRATCH) == scratch
        scratch_after = positioned([scratch], left_area)[0]
        assert scratch_after['client'] == scratch_size
        rect = scratch_after['frame']
        assert abs(2*rect['x']+rect['width']-2*left_area['x']-left_area['width']) <= 2
        assert abs(2*rect['y']+rect['height']-2*left_area['y']-left_area['height']) <= 2
        assert len(fixture_records(launched, 'launch')) == 1
        observations['scratchpad_remaining_output'] = dict(grant=grant, summon=summoned,
            secondary=scratch_first, primary=scratch_after)
        cases['scratchpad_summon_after_unplug_preserves_client_pixels'] = True

        manual = move(dock[0], 260, 340)
        retired = probe.inventory()
        retired_row = next(r for r in retired['rows'] if r['label'] == 'Mixed dock retired')
        retire(dock[2])
        replacement = make_window('Mixed dock retired', 1160, 390)
        replacement_rect = move(replacement, 1160, 390)
        assert replacement != dock[2]
        old_action = probe.exchange('Send_Palette', retired['generation'], str(retired_row['index']))
        assert old_action == {'error': {'code': 'stale_target'}}, old_action
        probe.release()

        mutate('reenable-secondary', ['--output', LEFT, '--primary'] + output_setup(169, 135))
        evidence['reenabled_randr'] = server_state(runtime, display, 'reenabled-randr', LEFT, 169)
        enabled = commit('reenabled-secondary', LEFT, {LEFT: 4, RIGHT: 8}, disabled['epoch'])
        before_replug_restore = measure(dock[:2])
        replug_report = restore('travel', 1, 2)
        untouched = positioned([dock[1]], enabled['workspaces'][RIGHT]['dynamic_work_area'])[0]
        assert untouched['client'] == before_replug_restore[1]['client']
        assert frame_rect(client, dock[0]) == manual
        assert client_size(client, dock[0]) == before_replug_restore[0]['client']
        assert frame_rect(client, replacement) == replacement_rect
        observations['replug_restore'] = dict(untouched=untouched, manual=manual,
            replacement=replacement_rect, retired_action=old_action, report=replug_report)
        cases['replug_restore_preserves_newer_move_and_skips_retired_allocation'] = True

        native_enabled = overview_refresh(native_disabled)
        observations['overview_replug'] = dict(native=native_enabled,
            desktops=verify_roles(enabled, native_enabled))
        view.wait(OVERVIEW)
        if s['args'].check_resources:
            verify_resources(before_resources)
        if not s['args'].no_screenshot:
            s['capture']('workspace-placement-mixed.png')
        expected = [] if s['args'].no_screenshot else ['workspace-placement-mixed.png']
        assert evidence['screenshots'] == expected
    finally:
        try:
            observations['retired_fixture_pids'] = stop_clients([launched])
        finally:
            if launched.exists():
                shutil.copy2(launched, s['out'] / launched.name)


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--build', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--xorg-config', type=Path,
        default=Path(__file__).with_name('xorg-dummy.conf'))
    parser.add_argument('--layout-only', action='store_true',
        help='Exercise input-driven layout and snapping without the docking scene.')
    parser.add_argument('--profile', choices=PROFILES, default='slate-dark')
    parser.add_argument('--check-resources', action='store_true',
        help='Measure and enforce Linux core, controller and overview Form limits.')
    parser.add_argument('--no-screenshot', action='store_true')
    args = parser.parse_args()
    if args.layout_only and args.check_resources:
        parser.error('--check-resources requires the mixed overview scene')
    config = args.xorg_config.resolve(strict=True)
    args.artifacts_dir.mkdir(parents=True, exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix='workspace-placement-mixed-',
        dir=args.artifacts_dir.resolve()))

    def expired(_signal, _frame):
        raise TimeoutError('mixed workspace placement deadline')

    previous = signal.signal(signal.SIGALRM, expired)
    signal.alarm(180)
    try:
        run(args, args.profile, root, scenario=scene,
            display_initializer=lambda runtime, evidence: start_display(runtime, evidence, config))
        path = root / args.profile / 'evidence.json'
        evidence = json.loads(path.read_text())
        assert evidence['status'] == 'passed' and not evidence['cleanup_failures'], path
        assert not evidence['observer_unexpected_x_errors'], path
        assert len(evidence['cases']) == (5 if args.layout_only else 9) and all(evidence['cases'].values()), path
        assert all(code is not None for code in evidence['children_after_cleanup'].values()), path
        print(path)
    finally:
        signal.alarm(0)
        signal.signal(signal.SIGALRM, previous)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
