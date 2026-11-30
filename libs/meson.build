libfvwm3_sources = files(
    'BidiJoin.c',
    'Bindings.c',
    'ClientMsg.c',
    'ColorUtils.c',
    'Colorset.c',
    'colorset_store.c',
    'CombineChars.c',
    'Cursor.c',
    'Event.c',
    'FBidi.c',
    'FEvent.c',
    'FGettext.c',
    'FImage.c',
    'FProperty.c',
    'FRender.c',
    'FRenderInit.c',
    'FScreen.c',
    'FSelection.c',
    'file_transfer_protocol.c',
    'FShape.c',
    'FTips.c',
    'Fft.c',
    'Ficonv.c',
    'Flocale.c',
    'font_shadow.c',
    'FlocaleCharset.c',
    'Grab.c',
    'Graphics.c',
    'ImageSafety.c',
    'image_input.c',
    'image_decompress.c',
    'image_process.c',
    'image_xbm.c',
    'image_svg_client.c',
    'image_svg_protocol.c',
    'image_effect.c',
    'image_effect_protocol.c',
    'image_effect_client.c',
    'geometry_transition.c',
    'icccm_size_hints.c',
    'Module.c',
    'module_packet_reader.c',
    'module_startup.c',
    'module_monitor.c',
    'module_ui_scale.c',
    'module_workarea.c',
    'module_x_service.c',
    'Parse.c',
    'Picture.c',
    'picture_argb.c',
    'picture_average.c',
    'picture_color.c',
    'picture_view.c',
    'picture_async.c',
    'background_plan.c',
    'image_background.c',
    'image_background_client.c',
    'image_png.c',
    'PictureBase.c',
    'PictureGraphics.c',
    'PictureImageLoader.c',
    'PictureUtils.c',
    'Rectangles.c',
    'Strings.c',
    'config_line.c',
    'config_origin.c',
    'policy_origin.c',
    'theme_origin.c',
    'startup_notification_policy.c',
    'startup_group_policy.c',
    'System.c',
    'Target.c',
    'WinMagic.c',
    'XError.c',
    'XResource.c',
    'atom_batch.c',
    'cJSON.c',
    'charmap.c',
    'envvar.c',
    'fio.c',
    'fd_safety.c',
    'flist.c',
    'fqueue.c',
    'fsm.c',
    'fvwmlib3.c',
    'fvwmrect.c',
    'fvwmsignal.c',
    'getpwuid.c',
    'gravity.c',
    'log.c',
    'modifiers.c',
    'monitor_ownership.c',
    'monitor_scale.c',
    'monitor_topology.c',
    'wm_ui_metrics.c',
    'ui_layout.c',
    'safemalloc.c',
    'setpgrp.c',
    'strtonum.c',
    'wcontext.c',
    'wild.c',
)

string_sources = files(
    'strlcat.c',
    'strlcpy.c',
)

# We don't build the string sources on macOS
# We probably could check for target_system, but nobody is cross-compiling _to_ macOS
if not (host_machine.system() == 'darwin')
    libfvwm3_sources += string_sources
endif

libfvwm3 = static_library(
    'fvwm3',
    sources: libfvwm3_sources,
    include_directories: includedirs,
    dependencies: all_compile_deps,
    install: false,
)

if graphics_eval_enabled
    graphics_eval_libraries = {}
    foreach backend : ['native', 'cairo']
        graphics_eval_libraries += {backend: static_library(
            'graphics-eval-' + backend,
            ['graphics_eval.c', 'graphics_eval_policy.c',
                'graphics_eval_observer.c'],
            include_directories: includedirs,
            dependencies: [summary_depvals['x11']] +
                (backend == 'cairo' ? [graphics_eval_cairo] : []),
            c_args: ['-DFVWM_GRAPHICS_EVAL_CAIRO=' +
                (backend == 'cairo' ? '1' : '0')],
            install: false,
        )}
    endforeach
endif

if layout_eval_enabled
    clay_layout_eval_library = static_library(
        'clay-layout-eval', 'clay_layout_eval.c',
        include_directories: includedirs,
        dependencies: [layout_eval_math],
        install: false,
    )
endif

# Keep optional segmentation out of libfvwm3 and unrelated module linkage.
text_grapheme_library = static_library(
    'text-grapheme', 'text_grapheme.c',
    include_directories: includedirs,
    dependencies: text_graphemes.found() ? [text_graphemes] : [],
    install: false,
)
text_grapheme_dep = declare_dependency(
    link_with: text_grapheme_library,
    dependencies: text_graphemes.found() ? [text_graphemes] : [],
)
