#!/usr/bin/env python3
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2, or any later version.
"""Exercise local XIM Compose commits and cancellation in the native Form."""
import argparse
import base64
import ctypes as C
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import selectors
import struct
import time

from colorset_live import WindowAttributes
from live_x_harness import HarnessRuntime, start_display_server, wait_for_predicate
from script_transport_live import packet, WORD
from selection_live import Event


def run(args):
    args.module = args.module.resolve()
    args.artifacts_dir.mkdir(parents=True, exist_ok=True)
    evidence = {'module_sha256': hashlib.sha256(args.module.read_bytes()).hexdigest(),
                'locale': args.locale, 'input_method': '@im=none', 'values': []}
    with HarnessRuntime(prefix='fvwm-form-compose-') as runtime:
        _, display = start_display_server(runtime, 'Xvfb',
            ['Xvfb', '-screen', '0', '800x600x24', '-noreset'],
            'xserver.log', time.monotonic() + 10)
        compose = runtime.root / 'Compose'
        compose.write_text('<Multi_key> <apostrophe> <e> : "é" U00E9\n',
                           encoding='utf-8')
        environment = runtime.environment({'DISPLAY': display,
            'LC_ALL': args.locale, 'LANG': args.locale,
            'XMODIFIERS': '@im=none', 'XCOMPOSEFILE': str(compose)})
        x = C.CDLL(ctypes.util.find_library('X11'))
        P, W = C.c_void_p, C.c_ulong
        signatures = {
            'XOpenDisplay': ([C.c_char_p], P),
            'XDefaultRootWindow': ([P], W),
            'XKeysymToKeycode': ([P, W], C.c_uint),
            'XDisplayKeycodes': ([P, C.POINTER(C.c_int), C.POINTER(C.c_int)], C.c_int),
            'XChangeKeyboardMapping': ([P, C.c_int, C.c_int, C.POINTER(W), C.c_int], C.c_int),
            'XQueryTree': ([P, W, C.POINTER(W), C.POINTER(W),
                           C.POINTER(C.POINTER(W)), C.POINTER(C.c_uint)], C.c_int),
            'XFetchName': ([P, W, C.POINTER(P)], C.c_int),
            'XFree': ([P], C.c_int),
            'XGetWindowAttributes': ([P, W, C.POINTER(WindowAttributes)], C.c_int),
            'XSendEvent': ([P, W, C.c_int, C.c_long, C.POINTER(Event)], C.c_int),
            'XSetInputFocus': ([P, W, C.c_int, W], C.c_int),
            'XSync': ([P, C.c_int], C.c_int),
            'XCloseDisplay': ([P], C.c_int),
        }
        for name, (arguments, result) in signatures.items():
            getattr(x, name).argtypes = arguments
            getattr(x, name).restype = result
        connection = x.XOpenDisplay(display.encode())
        assert connection
        incoming, producer = os.pipe()
        consumer, outgoing = os.pipe()
        process = None
        try:
            root = x.XDefaultRootWindow(connection)
            minimum, maximum = C.c_int(), C.c_int()
            x.XDisplayKeycodes(connection, C.byref(minimum), C.byref(maximum))
            # The fixture owns this disposable server and its keyboard map.
            compose_code = maximum.value
            symbol = W(0xff20)  # Multi_key
            x.XChangeKeyboardMapping(connection, compose_code, 1,
                                     C.byref(symbol), 1)
            reverse_code = maximum.value - 1
            assert reverse_code >= minimum.value
            reverse_symbols = (W * 2)(0xfe20, 0xfe20)  # ISO_Left_Tab
            x.XChangeKeyboardMapping(connection, reverse_code, 2,
                                     reverse_symbols, 1)
            x.XSync(connection, 0)
            process = runtime.start('form', [str(args.module), str(outgoing),
                str(incoming), '/dev/null', '0', '0', 'FormCompose'],
                'form.log', environment=environment, pass_fds=(incoming, outgoing))
            os.close(incoming)
            incoming = -1
            os.close(outgoing)
            outgoing = -1
            os.set_blocking(consumer, False)
            buffer, commands = bytearray(), []

            def receive(predicate, timeout=5):
                deadline = time.monotonic() + timeout
                with selectors.DefaultSelector() as ready:
                    ready.register(consumer, selectors.EVENT_READ)
                    while not predicate():
                        left = deadline - time.monotonic()
                        assert left > 0 and ready.select(left), commands
                        data = os.read(consumer, 65536)
                        assert data, commands
                        buffer.extend(data)
                        while len(buffer) >= 2 * WORD:
                            _, length = struct.unpack('@LL', buffer[:2 * WORD])
                            assert length < 20000
                            size = 3 * WORD + length
                            if len(buffer) < size:
                                break
                            commands.append(bytes(buffer[2 * WORD:2 * WORD + length]).decode())
                            del buffer[:size]

            receive(lambda: any('Send_ConfigInfo' in line for line in commands))
            os.write(producer, packet(1 << 18, (0, 0, 0), '*FvwmFormDefaultRead y'))
            os.write(producer, packet(1 << 19))
            receive(lambda: sum('Send_ConfigInfo' in line for line in commands) >= 2)
            config = ['Position 0', 'InputFont fixed', 'Line left',
                'Input first 12 ""', 'Line left', 'Input second 12 ""',
                'Line left', 'Button restart "Restart" F11',
                'Command Nop compose-restarted', 'Button continue "Observe" F12',
                'Command Nop compose-values x$(first:Base64) x$(second:Base64)',
                'Button continue "Cancel" ^[', 'Command Nop compose-cancelled']
            for line in config:
                os.write(producer, packet(1 << 18, (0, 0, 0), '*FormCompose' + line))
            os.write(producer, packet(1 << 19))
            receive(lambda: 'NOP FINISHED STARTUP' in commands)

            def frame():
                rr, parent = W(), W()
                children, count = C.POINTER(W)(), C.c_uint()
                assert x.XQueryTree(connection, root, C.byref(rr), C.byref(parent),
                                    C.byref(children), C.byref(count))
                try:
                    for window in children[:count.value]:
                        name = P()
                        if x.XFetchName(connection, window, C.byref(name)) and name:
                            try:
                                if C.string_at(name) == b'FormCompose':
                                    return window
                            finally:
                                x.XFree(name)
                finally:
                    if children:
                        x.XFree(children)
                return None

            shown = wait_for_predicate('FormCompose frame', frame,
                                       time.monotonic() + 5, process=process)
            attributes = WindowAttributes()
            wait_for_predicate('mapped FormCompose', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                attributes.map_state == 2, time.monotonic() + 5, process=process)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)

            def key(symbol, shift=False):
                event = Event()
                event.key.type, event.key.display = 2, connection
                event.key.window, event.key.root = shown, root
                event.key.same_screen = 1
                event.key.state = 1 if shift else 0
                if symbol == 0xff20:
                    event.key.keycode = compose_code
                elif symbol == 0xfe20:
                    event.key.keycode = reverse_code
                else:
                    event.key.keycode = x.XKeysymToKeycode(connection, symbol)
                assert event.key.keycode
                assert x.XSendEvent(connection, shown, 0, 1, C.byref(event))
                x.XSync(connection, 0)

            def observe(expected, label):
                before = sum(line.startswith('Nop compose-values ') for line in commands)
                key(0xffc9)
                receive(lambda: sum(line.startswith('Nop compose-values ') for line in commands) > before)
                raw = [line for line in commands if line.startswith('Nop compose-values ')][-1]
                values = [base64.urlsafe_b64decode(value[1:] + '===').decode('utf-8')
                          for value in raw[len('Nop compose-values '):].split()]
                evidence['values'].append({'label': label, 'expected': expected, 'actual': values})
                assert values == expected, (label, values, expected)

            def pending():
                key(0xff20)
                key(ord("'"))

            def restart():
                before = commands.count('Nop compose-restarted')
                key(0xffc8)
                receive(lambda: commands.count('Nop compose-restarted') > before)

            pending()
            key(ord('e'))
            observe(['é', ''], 'accented UTF-8 commit')
            pending()
            key(0xff09)
            key(ord('e'))
            observe(['é', 'e'], 'field traversal discards pending composition')
            pending()
            key(0xfe20, shift=True)
            key(ord('a'))
            observe(['aé', 'e'], 'ISO Left Tab reverses fields and cancels composition')
            restart()
            key(ord('a'))
            key(0xff09)
            key(ord('b'))
            pending()
            key(0xfe20)
            key(ord('c'))
            observe(['ca', 'b'], 'ISO Left Tab reverses fields without ShiftMask')
            restart()
            key(ord('a'))
            key(ord('b'))
            key(0xff50)  # Home places the caret before the existing text.
            pending()
            key(0xff57)  # End must cancel Compose and restore the end caret.
            key(ord('e'))
            observe(['abe', ''], 'End navigation discards pending composition')
            pending()
            restart()
            key(ord('e'))
            observe(['e', ''], 'restart discards pending composition')
            restart()
            pending()
            before = commands.count('Nop compose-cancelled')
            key(0xff1b)
            receive(lambda: commands.count('Nop compose-cancelled') > before)
            key(ord('e'))
            observe(['e', ''], 'Escape action discards pending composition')
            restart()
            pending()
            x.XSetInputFocus(connection, root, 1, 0)
            x.XSync(connection, 0)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)
            key(ord('e'))
            observe(['e', ''], 'focus loss discards pending composition')
            restart()
            pending()
            os.write(producer, packet(1 << 18, (0, 0, 0), '*FormComposeUnMap'))
            wait_for_predicate('unmapped FormCompose', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                attributes.map_state == 0, time.monotonic() + 5, process=process)
            os.write(producer, packet(1 << 18, (0, 0, 0), '*FormComposeMap'))
            wait_for_predicate('remapped FormCompose', lambda:
                x.XGetWindowAttributes(connection, shown, C.byref(attributes)) and
                attributes.map_state == 2, time.monotonic() + 5, process=process)
            x.XSetInputFocus(connection, shown, 1, 0)
            x.XSync(connection, 0)
            key(ord('e'))
            observe(['e', ''], 'hide discards pending composition')
            evidence['status'] = 'passed'
        finally:
            if process is not None:
                process.close(time.monotonic() + 3)
                (args.artifacts_dir / 'form.log').write_bytes(process.log_path.read_bytes())
            for descriptor in (incoming, outgoing, producer, consumer):
                if descriptor >= 0:
                    os.close(descriptor)
            x.XCloseDisplay(connection)
            (args.artifacts_dir / 'evidence.json').write_text(json.dumps(evidence, indent=2) + '\n')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', type=Path, required=True)
    parser.add_argument('--artifacts-dir', type=Path, required=True)
    parser.add_argument('--locale', default='C.UTF-8')
    run(parser.parse_args())
