#!/bin/sh
# This program is free software; you can redistribute it and/or modify it
# under the GNU General Public License, version 2 or any later version.
# Owner-run only: one Linux profile, no container/VM orchestration or downloads.
set -eu
if [ "$#" -ne 3 ]; then
    echo "usage: $0 SOURCE_ROOT GENERATED_CONFIG_DIR NEW_EVIDENCE_DIR" >&2
    exit 2
fi
source_root=$1
config_dir=$2
output_dir=$3
[ -f "$source_root/tests/test_form_accessibility_backend.c" ]
[ -f "$config_dir/config.h" ]
# Refuse to overwrite prior receipts; the lead owns retention and cleanup.
mkdir "$output_dir"
ulimit -c 0
{
    date -u
    uname -a
    "${CC:-cc}" --version
    pkg-config --modversion dbus-1
    sha256sum "$source_root/libs/module_accessibility.c" \
        "$source_root/libs/module_accessibility.h" \
        "$source_root/tests/test_form_accessibility_backend.c"
} > "$output_dir/inputs.txt" 2>&1
# pkg-config output is intentionally split into compiler flag words.
# shellcheck disable=SC2046
"${CC:-cc}" -std=c11 -D_POSIX_C_SOURCE=200809L -DFORM_ACCESSIBILITY_DBUS=1 \
    -UNDEBUG -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined \
    -Wall -Wextra -Werror -Wpedantic \
    -I"$config_dir" -I"$source_root" $(pkg-config --cflags dbus-1) \
    "$source_root/tests/test_form_accessibility_backend.c" \
    "$source_root/libs/module_accessibility.c" \
    -Wl,--wrap=dbus_connection_send_with_reply_and_block \
    -Wl,--wrap=dbus_connection_send \
    -Wl,--wrap=dbus_connection_read_write \
    -Wl,--wrap=dbus_connection_get_outgoing_size \
    -Wl,--wrap=dbus_connection_get_dispatch_status \
    -Wl,--wrap=dbus_connection_pop_message \
    -pthread $(pkg-config --libs dbus-1) \
    -o "$output_dir/test-form-accessibility-backend" \
    > "$output_dir/build.log" 2>&1
# A private base-system bus supplies real connection registration; only the
# selected backend transport calls are wrapped. This is no real socket-stall claim.
set +e
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
    timeout 45s dbus-run-session -- "$output_dir/test-form-accessibility-backend" \
    > "$output_dir/run.log" 2>&1
result=$?
set -e
printf '%s\n' "$result" > "$output_dir/exit-status.txt"
cat "$output_dir/run.log"
exit "$result"
