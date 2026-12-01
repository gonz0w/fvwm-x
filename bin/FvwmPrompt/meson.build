# Fvwmprompt is written in golang. Unfortunately there is still
# no automagic in meson to handle golang projects. So we have to
# do it manually.

# Extract all of the go sources from the current directory
r = run_command('find-go-sources.sh', meson.current_source_dir(), check: true)
fvwmprompt_files = r.stdout().strip().split()
# Explicit service inputs make source additions visible to existing
# incremental builds when this build definition changes.
foreach filemanager_source : [
    'internal/desktopcontroller/preview_focus_test.go',
    'internal/desktopcontroller/clipboard_view.go',
    'internal/desktopcontroller/clipboard_view_test.go',
    'internal/clipboard/native_view_fixture_test.go',
    'internal/configsource/source.go',
    'internal/configsource/source_test.go',
    'internal/desktopinspect/binding_provenance.go',
    'internal/desktopinspect/binding_provenance_test.go',
    'internal/desktopinspect/policy_provenance.go',
    'internal/desktopinspect/policy_provenance_test.go',
    'internal/desktopinspect/theme_provenance.go',
    'internal/desktopinspect/theme_provenance_test.go',
    'internal/desktopcontroller/native_settings.go',
    'internal/desktopcontroller/native_settings_wire.go',
    'internal/desktopcontroller/native_settings_supervisor.go',
    'internal/desktopcontroller/native_settings_test.go',
    'internal/desktopcontroller/core_reply.go',
    'internal/desktopcontroller/docking.go',
    'internal/desktopcontroller/docking_test.go',
    'internal/desktopcontroller/docking_state.go',
    'internal/desktopcontroller/docking_state_test.go',
    'internal/desktopcontroller/scratchpads.go',
    'internal/desktopcontroller/scratchpads_test.go',
    'internal/desktopcontroller/workspace_tools.go',
    'internal/desktopcontroller/workspace_tools_test.go',
    'internal/desktopsettings/application_test.go',
    'internal/desktopsettings/components_test.go',
    'internal/desktopcontroller/theme_reload.go',
    'internal/desktopcontroller/theme_reload_test.go',
    'internal/desktopsettings/palettes.go',
    'internal/desktopsettings/palettes_test.go',
    'internal/desktopworker/palettes.go',
    'internal/desktopworker/palettes_test.go',
    'cmd/fvwmfilebrowser/filemanager_child.go',
    'cmd/fvwmfilebrowser/filemanager_plan.go',
    'cmd/fvwmfilebrowser/filemanager_service.go',
    'cmd/fvwmfilebrowser/filemanager_plan_test.go',
    'cmd/fvwmfilebrowser/filemanager_service_test.go',
]
    if not fvwmprompt_files.contains(filemanager_source)
        fvwmprompt_files += filemanager_source
    endif
endforeach
fvwmprompt_files += 'go.mod'
fvwmprompt_files += 'go.sum'
fvwmprompt_files += 'internal/commandmeta/commands.json'

fvwmprompt_build = meson.current_source_dir()
fvwmprompt_output = meson.current_build_dir() + '/FvwmPrompt'
# Keep SDK compilation job-local and reuse it for the native tests.
fvwmprompt_go_cache = meson.current_build_dir() / 'go-cache'

fvwmprompt = custom_target(
    'FvwmPrompt',
    output: 'FvwmPrompt',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang,
        'build',
        '-C', fvwmprompt_build,
        '-v',
        '-mod=vendor',
        '-o', fvwmprompt_output,
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'prompt-client',
)

# Compile test-only SDK dependencies during the build, before the runtime
# test deadline. These binaries are private build outputs, never installed.
fvwmprompt_test_binaries = custom_target(
    'FvwmPrompt-test-binaries',
    output: [
        'FvwmPrompt.test', 'fvwmcommand.test', 'fvwmdesktopworker.test',
        'desktopworker.test', 'desktopsettings.test', 'desktopcheck.test',
        'configsource.test', 'desktopcontroller.test', 'fvwmdesktop.test',
        'runtimepath.test',
        'fvwmmenudesktop.test', 'fvwmmenudirectory.test',
        'fvwmmenuxlock.test', 'fvwmscriptcom.test', 'xdgmenu.test',
        'xdgsource.test', 'iconrender.test', 'trayicons.test', 'transport.test',
        'fvwmfilebrowser.test', 'collection.test', 'filemodel.test',
        'filejobs.test', 'filetransfer.test',
        'fvwmpinboard.test', 'pinboard.test',
        'commandmeta.test', 'desktopinspect.test', 'viewbinding.test', 'actionpalette.test',
        'startuplaunch.test', 'sessionowner.test', 'fvwmsession.test',
        'sessionservice.test', 'sessionprovider.test', 'clipboard.test',
        'fvwmclipboard.test',
    ],
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'test', '-C', fvwmprompt_build, '-mod=vendor',
        '-c', '-o', meson.current_build_dir() + '/', './...',
    ],
    build_by_default: false,
)

prompt_test_env = environment()
prompt_test_env.set('GOCACHE', fvwmprompt_go_cache)
prompt_test_env.set('GOTOOLCHAIN', 'local')
prompt_test_env.set('GOPROXY', 'off')
test('prompt-transport', golang,
    args: ['test', '-C', fvwmprompt_build, '-mod=vendor', './...'],
    depends: fvwmprompt_test_binaries,
    env: prompt_test_env,
    timeout: 180,
)
test('prompt-client', py,
    args: [files('../../tests/test_prompt_client.py'), '--prompt', fvwmprompt],
    timeout: 60,
)

# Numeric-only clipboard control, using the existing private session endpoint.
# This client never enables capture or reads a payload representation.
fvwm_clipboard = custom_target(
    'fvwm-clipboard',
    output: 'fvwm-clipboard',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-o', meson.current_build_dir() / 'fvwm-clipboard', './cmd/fvwmclipboard',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'clipboard-client',
)

# The command client shares the standard-library transport; no readline or
# color dependencies enter this executable.
fvwmcommand = custom_target(
    'FvwmCommand',
    output: 'FvwmCommand',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X main.version=' + meson.project_version() + '-' + file_config.get('VERSIONINFO'),
        '-o', meson.current_build_dir() / 'FvwmCommand', './cmd/fvwmcommand',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'command-client',
)
# Real deadline probes need an uncontended test slot, including under QEMU.
test('command-client', py,
    args: [files('../../tests/test_command_client.py'), '--command', fvwmcommand],
    timeout: 90,
    is_parallel: false,
)

# This standalone menu producer uses only the Go standard library.
fvwm_menu_xlock = custom_target(
    'fvwm-menu-xlock',
    output: 'fvwm-menu-xlock',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X main.version=' + meson.project_version(),
        '-o', meson.current_build_dir() / 'fvwm-menu-xlock',
        './cmd/fvwmmenuxlock',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'xlock-menu',
)
test('xlock-menu-contracts', py,
    args: [files('../../tests/test_utility_contracts.py'),
        '--xlock', fvwm_menu_xlock,
        '--xlock-version', meson.project_version()],
    timeout: 60,
)
test('xlock-menu', py,
    args: [files('../../tests/test_xlock_menu.py'), '--xlock', fvwm_menu_xlock],
    timeout: 180,
    is_parallel: false,
)

# Directory menus share the standard-library utility runtime.
fvwm_menu_directory = custom_target(
    'fvwm-menu-directory',
    output: 'fvwm-menu-directory',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X main.version=' + meson.project_version()
            + ' -X main.pngEnabled=' + (libpng.found() ? 'true' : 'false')
            + ' -X main.svgEnabled=' + (librsvg.found() ? 'true' : 'false')
            + ' -X main.xpmEnabled=' + (xpm.found() ? 'true' : 'false'),
        '-o', meson.current_build_dir() / 'fvwm-menu-directory',
        './cmd/fvwmmenudirectory',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'directory-menu',
)
test('directory-menu-contracts', py,
    args: [files('../../tests/test_utility_contracts.py'),
        '--directory', fvwm_menu_directory,
        '--directory-version', meson.project_version()],
    timeout: 60,
)
test('directory-menu', py,
    args: [files('../../tests/test_directory_menu.py'),
        '--directory', fvwm_menu_directory],
    timeout: 180,
)

# Paired with the installed native Script example; no extra Go dependencies.
fvwm_script_com = custom_target(
    'fvwm-script-ComExample',
    output: 'fvwm-script-ComExample',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-o', meson.current_build_dir() / 'fvwm-script-ComExample',
        './cmd/fvwmscriptcom',
    ],
    install: true,
    install_dir: fvwm_datadir,
    install_tag: 'script-com-example',
)
test('script-com-example', py,
    args: [files('../../tests/test_script_com_example.py'),
        '--helper', fvwm_script_com],
    timeout: 180,
)

# Coordinated XDG provider/settings port; acquisition has a bounded worker and
# applications stay literal typed records until launch. No new Go dependency.
# Binaries installed in bindir need the actual private module helper directory.
# Preserve Go's independent -ldflags quoting for configured paths with spaces.
startup_module_linker = 'github.com/fvwmorg/FvwmPrompt/internal/startuplaunch.ModuleDirectory=' + fvwm_moduledir
if not startup_module_linker.contains('\'')
    startup_module_linker = '\'' + startup_module_linker + '\''
elif not startup_module_linker.contains('"')
    startup_module_linker = '"' + startup_module_linker + '"'
endif
fvwm_menu_desktop = custom_target(
    'fvwm-menu-desktop',
    output: 'fvwm-menu-desktop',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X ' + startup_module_linker
            + ' -X main.version=' + meson.project_version()
            + ' -X main.pngEnabled=' + (libpng.found() ? 'true' : 'false')
            + ' -X main.svgEnabled=' + (librsvg.found() ? 'true' : 'false')
            + ' -X main.xpmEnabled=' + (xpm.found() ? 'true' : 'false'),
        '-o', meson.current_build_dir() / 'fvwm-menu-desktop',
        './cmd/fvwmmenudesktop',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'desktop-menu',
)
test('desktop-menu', py,
    args: [files('../../tests/test_xdg_desktop.py'),
        '--provider', fvwm_menu_desktop],
    timeout: 180,
)

# Optional native-Form collection consumer and isolated directory/action worker.
# Standard library only; adoption remains an explicit configuration choice.
filemanager_bus_linker = 'main.fileManagerBusHelperPath=' + (fvwm_moduledir / 'fvwm-session-bus')
if not filemanager_bus_linker.contains('\'')
    filemanager_bus_linker = '\'' + filemanager_bus_linker + '\''
elif not filemanager_bus_linker.contains('"')
    filemanager_bus_linker = '"' + filemanager_bus_linker + '"'
endif
file_transfer_linker = 'main.fileTransferHelperInstallPath=' + (fvwm_moduledir / 'fvwm-file-transfer')
if not file_transfer_linker.contains('\'')
    file_transfer_linker = '\'' + file_transfer_linker + '\''
elif not file_transfer_linker.contains('"')
    file_transfer_linker = '"' + file_transfer_linker + '"'
endif
fvwm_file_browser = custom_target(
    'fvwm-file-browser',
    output: 'fvwm-file-browser',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X ' + startup_module_linker + ' -X ' + filemanager_bus_linker
            + ' -X ' + file_transfer_linker,
        '-o', meson.current_build_dir() / 'fvwm-file-browser',
        './cmd/fvwmfilebrowser',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'file-browser',
)
# Portable folder role is available only with its installed Go consumer.
# Installing an entry never changes user MIME defaults.
install_data('fvwm-file-browser.desktop',
    install_dir: get_option('datadir') / 'applications',
    install_tag: 'file-browser',
)
test('file-browser-policy', golang,
    args: ['test', '-C', fvwmprompt_build, '-json', '-count=1', '-mod=vendor',
        './internal/collection', './internal/filemodel', './internal/filejobs',
        './internal/filetransfer',
        './cmd/fvwmfilebrowser', './cmd/fvwmcommand', './transport'],
    env: prompt_test_env,
    timeout: 180,
)

# Optional data-only desktop references, paired with the native shaped canvas.
fvwm_pinboard_owner = custom_target(
    'fvwm-pinboard',
    output: 'fvwm-pinboard',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-o', meson.current_build_dir() / 'fvwm-pinboard',
        './cmd/fvwmpinboard',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'pinboard',
)
test('pinboard-owner-policy', golang,
    args: ['test', '-C', fvwmprompt_build, '-json', '-count=1', '-mod=vendor',
        './internal/pinboard', './internal/filemodel', './cmd/fvwmpinboard'],
    depends: fvwmprompt_test_binaries,
    env: prompt_test_env,
    timeout: 180,
)

# The resident owner imports settings policy directly; commits/leases never
# cross a worker boundary. Only acquisition/capture jobs remain isolated.
# Go parses -ldflags as a quoted argument list, independently of the shell.
# Preserve spaces/apostrophes in ordinary configured installation paths.
desktop_data_linker = 'main.dataDirectory=' + fvwm_datadir
if not desktop_data_linker.contains('\'')
    desktop_data_linker = '\'' + desktop_data_linker + '\''
elif not desktop_data_linker.contains('"')
    desktop_data_linker = '"' + desktop_data_linker + '"'
endif
desktop_native_linker = 'main.nativeSettingsHelperPath=' + (fvwm_moduledir / 'fvwm-native-settings')
if not desktop_native_linker.contains('\'')
    desktop_native_linker = '\'' + desktop_native_linker + '\''
elif not desktop_native_linker.contains('"')
    desktop_native_linker = '"' + desktop_native_linker + '"'
endif
fvwm_desktop = custom_target(
    'FvwmDesktop',
    output: 'FvwmDesktop',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X ' + startup_module_linker + ' -X ' + desktop_data_linker
            + ' -X ' + desktop_native_linker
            + ' -X main.pngEnabled=' + (libpng.found() ? 'true' : 'false'),
        '-o', meson.current_build_dir() / 'FvwmDesktop',
        './cmd/fvwmdesktop',
    ],
    install: true,
    install_dir: fvwm_moduledir,
    install_tag: 'desktop-controller',
)

# Nonresident acquisition/actions for the existing desktop controller.
fvwm_desktop_worker = custom_target(
    'fvwm-desktop-worker',
    output: 'fvwm-desktop-worker',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-o', meson.current_build_dir() / 'fvwm-desktop-worker',
        './cmd/fvwmdesktopworker',
    ],
    install: true,
    install_dir: fvwm_moduledir,
    install_tag: 'desktop-controller',
)
desktop_worker_env = environment()
desktop_worker_env.set('FVWM_DESKTOP_WORKER', fvwm_desktop_worker.full_path())
test('desktop-worker-policy', golang,
    args: ['test', '-C', fvwmprompt_build, '-mod=vendor',
        './internal/desktopworker', './cmd/fvwmdesktopworker',
        './internal/desktopsettings', './internal/desktopcheck',
        './internal/desktopcontroller', './cmd/fvwmdesktop'],
    env: prompt_test_env,
    timeout: 180,
)
desktop_worker_env.set('FVWM_DESKTOP_CONTROLLER', fvwm_desktop.full_path())
test('desktop-worker-client', py,
    args: [files('../../tests/test_desktop_worker.py')],
    env: desktop_worker_env,
    depends: [fvwm_desktop, fvwm_desktop_worker],
    timeout: 90,
)

# The default login parent owns startup once; it uses no new Go dependency.
session_wm_linker = 'main.wmPath=' + (bindir / 'fvwm3')
if not session_wm_linker.contains('\'')
    session_wm_linker = '\'' + session_wm_linker + '\''
elif not session_wm_linker.contains('"')
    session_wm_linker = '"' + session_wm_linker + '"'
endif
session_bus_linker = 'main.busHelperPath=' + (fvwm_moduledir / 'fvwm-session-bus')
if not session_bus_linker.contains('\'')
    session_bus_linker = '\'' + session_bus_linker + '\''
elif not session_bus_linker.contains('"')
    session_bus_linker = '"' + session_bus_linker + '"'
endif
fvwm_session = custom_target(
    'fvwm-session',
    output: 'fvwm-session',
    input: fvwmprompt_files,
    command: [
        'env', 'GOCACHE=' + fvwmprompt_go_cache,
        'GOTOOLCHAIN=local', 'GOPROXY=off', 'GOSUMDB=off',
        golang, 'build', '-C', fvwmprompt_build, '-mod=vendor',
        '-ldflags', '-X ' + session_wm_linker + ' -X ' + session_bus_linker,
        '-o', meson.current_build_dir() / 'fvwm-session',
        './cmd/fvwmsession',
    ],
    install: true,
    install_dir: bindir,
    install_tag: 'session-startup',
)
