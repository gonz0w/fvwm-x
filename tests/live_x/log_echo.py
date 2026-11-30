# This program is free software; you can redistribute it and/or modify
# it under the GNU General Public License, version 2 or later.
"""Read controlled Echo diagnostics with optional native source provenance."""
import json


def echo_messages(text):
    messages = []
    decoder = json.JSONDecoder()
    for line in text.splitlines():
        _, marker, payload = line.partition('CMD_Echo: ')
        if not marker:
            continue
        if payload.startswith('{'):
            try:
                origin, end = decoder.raw_decode(payload)
            except ValueError:
                origin, end = None, 0
            if (isinstance(origin, dict) and
                    type(origin.get('version')) is int and
                    origin['version'] == 1 and origin.get('kind') in
                    ('file', 'generated', 'invocation', 'unavailable') and
                    payload[end:end + 1] == ' '):
                payload = payload[end + 1:]
        messages.append(payload)
    return messages
