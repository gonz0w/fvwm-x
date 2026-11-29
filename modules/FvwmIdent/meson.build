install_data(
    'ConfigFvwmIdent',
    install_dir: join_paths(datadir, meson.project_name()),
)

fvwm_ident = executable(
    'FvwmIdent',
    sources: 'FvwmIdent.c',
    dependencies: all_compile_deps + localized_text_runtime_deps,
    include_directories: includedirs,
    install_dir: fvwm_moduledir,
    install: true,
    link_with: libfvwm3,
)
