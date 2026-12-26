cmake_minimum_required(VERSION 3.20)
project(grandma2_native_research VERSION 0.0.1 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
find_package(ZLIB REQUIRED)
add_library(gma2_container src/container.cpp src/record.cpp src/binary_reader.cpp src/root_start.cpp src/tree.cpp src/cue.cpp src/cue_levels.cpp)
target_include_directories(gma2_container PUBLIC include)
target_link_libraries(gma2_container PUBLIC ZLIB::ZLIB)
target_compile_options(gma2_container PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_library(gma2_effects src/effect_curve.cpp)
target_include_directories(gma2_effects PUBLIC include)
# Original sampled-curve arithmetic uses separate binary32 operations.
target_compile_options(gma2_effects PRIVATE -Wall -Wextra -Wpedantic -Wconversion -fno-fast-math -ffp-contract=off)
add_executable(gma2-container-inspect src/container_inspect.cpp)
target_link_libraries(gma2-container-inspect PRIVATE gma2_container)

# Native Linux show reader: understands real grandMA2 show files.
add_library(gma2_show src/show_file.cpp)
target_include_directories(gma2_show PUBLIC include)
target_link_libraries(gma2_show PUBLIC gma2_container)
target_compile_options(gma2_show PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

add_executable(gma2-show src/show_cli.cpp)
target_link_libraries(gma2-show PRIVATE gma2_show)
target_compile_options(gma2-show PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
include(CTest)
if(BUILD_TESTING)
 add_executable(container-tests tests/container_tests.cpp)
 target_link_libraries(container-tests PRIVATE gma2_container)
 add_test(NAME container-unit COMMAND container-tests)
 add_executable(binary-reader-tests tests/binary_reader_tests.cpp)
 target_link_libraries(binary-reader-tests PRIVATE gma2_container)
 add_test(NAME binary-reader-unit COMMAND binary-reader-tests)
 add_executable(record-tests tests/record_tests.cpp)
 target_link_libraries(record-tests PRIVATE gma2_container)
 add_test(NAME record-unit COMMAND record-tests)
 add_executable(root-start-tests tests/root_start_tests.cpp)
 target_link_libraries(root-start-tests PRIVATE gma2_container)
 add_test(NAME root-start-unit COMMAND root-start-tests)
 add_executable(effect-curve-tests tests/effect_curve_tests.cpp)
 target_link_libraries(effect-curve-tests PRIVATE gma2_effects)
 add_test(NAME effect-curve-unit COMMAND effect-curve-tests)
 add_executable(cue-tests tests/cue_tests.cpp)
 target_link_libraries(cue-tests PRIVATE gma2_container)
 add_test(NAME cue-unit COMMAND cue-tests)
 add_executable(tree-tests tests/tree_tests.cpp)
 target_link_libraries(tree-tests PRIVATE gma2_container)
 add_test(NAME tree-unit COMMAND tree-tests)
 add_executable(show-file-tests tests/show_file_tests.cpp)
 target_link_libraries(show-file-tests PRIVATE gma2_show)
 add_test(NAME show-file-unit COMMAND show-file-tests)
 add_executable(cue-levels-tests tests/cue_levels_tests.cpp)
 target_link_libraries(cue-levels-tests PRIVATE gma2_show)
 target_compile_options(cue-levels-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME cue-levels-unit COMMAND cue-levels-tests)
 add_executable(show-patch-tests tests/show_patch_tests.cpp)
 target_link_libraries(show-patch-tests PRIVATE gma2port_ui)
 target_compile_options(show-patch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME show-patch-unit COMMAND show-patch-tests)
 add_executable(group-members-tests tests/group_members_tests.cpp)
 target_link_libraries(group-members-tests PRIVATE gma2port_ui)
 target_compile_options(group-members-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME group-members-unit COMMAND group-members-tests)
 add_executable(setup-bar-tests tests/setup_bar_tests.cpp)
 target_link_libraries(setup-bar-tests PRIVATE gma2port_ui)
 target_compile_options(setup-bar-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME setup-bar-unit COMMAND setup-bar-tests)
 add_executable(edit-fixture-tests tests/edit_fixture_tests.cpp)
 target_link_libraries(edit-fixture-tests PRIVATE gma2port_ui)
 target_compile_options(edit-fixture-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME edit-fixture-unit COMMAND edit-fixture-tests)
 add_executable(patch-layers-tests tests/patch_layers_tests.cpp)
 target_link_libraries(patch-layers-tests PRIVATE gma2port_ui)
 target_compile_options(patch-layers-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME patch-layers-unit COMMAND patch-layers-tests)
 add_executable(assign-executor-tests tests/assign_executor_tests.cpp)
 target_link_libraries(assign-executor-tests PRIVATE gma2port_ui)
 target_compile_options(assign-executor-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
 add_test(NAME assign-executor-unit COMMAND assign-executor-tests)
 set(DEMO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/vendor/gma2/demoshows")
 if(EXISTS "${DEMO_DIR}/rpu demo show.show.gz" AND EXISTS "${DEMO_DIR}/gma2_start_show.show.gz")
  add_test(NAME record-vendor-demos COMMAND record-tests "${DEMO_DIR}/rpu demo show.show.gz" "${DEMO_DIR}/gma2_start_show.show.gz")
  add_test(NAME root-start-vendor-demos COMMAND root-start-tests "${DEMO_DIR}/rpu demo show.show.gz" "${DEMO_DIR}/gma2_start_show.show.gz")
  add_test(NAME cue-vendor-demos COMMAND cue-tests "${DEMO_DIR}/rpu demo show.show.gz")
  add_test(NAME tree-vendor-demos COMMAND tree-tests "${DEMO_DIR}/rpu demo show.show.gz" "${DEMO_DIR}/gma2_start_show.show.gz")
  add_test(NAME show-file-vendor-demos COMMAND show-file-tests "${DEMO_DIR}/rpu demo show.show.gz" "${DEMO_DIR}/gma2_start_show.show.gz")
 endif()
endif()

# --- Native port: independent UI, no Wine, no toolkit ----------------------
# Own Xlib window + own software renderer and a bounded Expat fixture XML reader.
find_package(X11 REQUIRED)
find_package(EXPAT REQUIRED)
add_library(gma2port_ui port/src/backup.cpp port/src/ui.cpp port/src/browser.cpp port/src/command_line.cpp port/src/command.cpp port/src/programmer.cpp port/src/show_summary.cpp port/src/fade.cpp port/src/artnet.cpp port/src/patch.cpp port/src/fixture_profile.cpp port/src/fixture_library.cpp port/src/fixture_instance_import.cpp port/src/sacn.cpp port/src/output.cpp port/src/console.cpp port/src/executor.cpp port/src/effect.cpp port/src/show_save.cpp port/src/native_save.cpp port/src/show_load.cpp port/src/native_view_import.cpp port/src/native_view_projection.cpp port/src/native_view_thumbnail.cpp port/src/input.cpp port/src/discovery.cpp port/src/workspace.cpp port/src/sheet_bars.cpp port/src/sheet_scroll.cpp port/src/console_panel.cpp port/src/text.cpp port/src/sheet_options.cpp port/src/setup_tree.cpp port/src/command_dialogs.cpp port/src/window_layout.cpp port/src/cell_edit.cpp port/src/filters.cpp port/src/attribute_columns.cpp port/src/pool.cpp port/src/masters.cpp port/src/playback_window.cpp port/src/dmx_sheet.cpp port/src/readout.cpp port/src/channel_sheet.cpp port/src/setup_bar.cpp port/src/edit_fixture.cpp port/src/patch_layers.cpp port/src/assign_executor.cpp port/src/presets.cpp port/src/console_view.cpp port/src/stage_view.cpp port/src/stage_3d.cpp port/src/stage_3d_scene.cpp port/src/native_stage_positions.cpp port/src/native_channel_attributes.cpp port/src/sequence_window.cpp port/src/info_window.cpp port/src/native_info_notes.cpp port/src/monitor_windows.cpp port/src/layout_window.cpp port/src/color_picker_window.cpp port/src/native_layouts.cpp port/src/control_windows.cpp port/src/system_windows.cpp port/src/page_windows.cpp port/src/universe_window.cpp port/src/smart_window.cpp port/src/help_window.cpp port/src/camera_pool.cpp port/src/form_pool.cpp port/src/camera_form_io.cpp port/src/selection_pools.cpp port/src/selection_pool_windows.cpp port/src/selection_pools_io.cpp port/src/timecode_store.cpp port/src/timecode_store_io.cpp port/src/timecode_windows.cpp port/src/timecode_console.cpp port/src/agenda_media_io.cpp port/src/agenda_window.cpp port/src/auxiliary_pools_io.cpp port/src/channel_pages.cpp port/src/console_programming_access.cpp port/src/device_windows.cpp port/src/group_master.cpp port/src/image_pool.cpp port/src/local_pcm_source.cpp port/src/master_window.cpp port/src/matricks_router.cpp port/src/media_preview.cpp port/src/native_master_assignments.cpp port/src/native_timer_inventory.cpp port/src/plugin_pool.cpp port/src/sound_input_window.cpp port/src/stage6_agenda_console.cpp port/src/stage6_console.cpp port/src/stage6_show_state.cpp port/src/world_access_router.cpp port/src/timer_pool_window.cpp)
target_include_directories(gma2port_ui PUBLIC port/include)
target_link_libraries(gma2port_ui PUBLIC gma2_show gma2_effects EXPAT::EXPAT)
target_compile_options(gma2port_ui PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

add_executable(browser-tests tests/browser_tests.cpp)
target_link_libraries(browser-tests PRIVATE gma2port_ui)
target_compile_options(browser-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_test(NAME browser-unit COMMAND browser-tests)

add_executable(command-line-tests tests/command_line_tests.cpp)
target_link_libraries(command-line-tests PRIVATE gma2port_ui)
target_compile_options(command-line-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_test(NAME command-line-unit COMMAND command-line-tests)

add_executable(command-tests tests/command_tests.cpp)
target_link_libraries(command-tests PRIVATE gma2port_ui)
target_compile_options(command-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_test(NAME command-unit COMMAND command-tests)

add_executable(programmer-tests tests/programmer_tests.cpp)
target_link_libraries(programmer-tests PRIVATE gma2port_ui)
target_compile_options(programmer-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_test(NAME programmer-unit COMMAND programmer-tests)

add_executable(fade-tests tests/fade_tests.cpp)
target_link_libraries(fade-tests PRIVATE gma2port_ui)
target_compile_options(fade-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
add_test(NAME fade-unit COMMAND fade-tests)

add_executable(gma2-port port/src/main.cpp)
target_link_libraries(gma2-port PRIVATE gma2port_ui X11::X11)
target_compile_options(gma2-port PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

# Offscreen renderer: same Ui/Surface code, no X11. Used to verify the frame
# deterministically instead of depending on a screenshot.
add_executable(gma2-port-offscreen port/src/offscreen.cpp)
target_link_libraries(gma2-port-offscreen PRIVATE gma2port_ui ZLIB::ZLIB)
target_compile_options(gma2-port-offscreen PRIVATE -Wall -Wextra -Wpedantic -Wconversion)

# Tests must never be built with NDEBUG. All of them use assert() as the check
# itself, so a Release build would empty every test while still reporting pass.
# This is not cosmetic: it was silently true for every test target before.
foreach(test_target
    container-tests binary-reader-tests record-tests root-start-tests
    effect-curve-tests cue-tests tree-tests show-file-tests browser-tests
    command-line-tests command-tests programmer-tests fade-tests)
  target_compile_options(${test_target} PRIVATE -UNDEBUG)
endforeach()

add_executable(artnet-tests tests/artnet_tests.cpp)
target_link_libraries(artnet-tests PRIVATE gma2port_ui)
target_compile_options(artnet-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME artnet-unit COMMAND artnet-tests)

add_executable(console-tests tests/console_tests.cpp)
target_link_libraries(console-tests PRIVATE gma2port_ui)
target_compile_definitions(console-tests PRIVATE GMA2_DEMO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/vendor/gma2/demoshows")
target_compile_options(console-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME console-unit COMMAND console-tests)
add_executable(sequence-window-tests tests/sequence_window_tests.cpp)
target_link_libraries(sequence-window-tests PRIVATE gma2port_ui)
target_compile_options(sequence-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME sequence-window COMMAND sequence-window-tests)
add_executable(info-window-tests tests/info_window_tests.cpp)
target_link_libraries(info-window-tests PRIVATE gma2port_ui)
target_compile_options(info-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME info-window COMMAND info-window-tests)
add_executable(native-info-notes-tests tests/native_info_notes_tests.cpp)
target_link_libraries(native-info-notes-tests PRIVATE gma2port_ui)
target_compile_options(native-info-notes-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-info-notes COMMAND native-info-notes-tests)
add_executable(monitor-window-tests tests/monitor_window_tests.cpp)
target_link_libraries(monitor-window-tests PRIVATE gma2port_ui)
target_compile_options(monitor-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME monitor-window COMMAND monitor-window-tests)
add_executable(layout-window-tests tests/layout_window_tests.cpp)
target_link_libraries(layout-window-tests PRIVATE gma2port_ui)
target_compile_options(layout-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME layout-window COMMAND layout-window-tests)
add_executable(layout-show-tests tests/layout_show_tests.cpp)
target_link_libraries(layout-show-tests PRIVATE gma2port_ui)
target_compile_options(layout-show-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME layout-show COMMAND layout-show-tests)
add_executable(native-layouts-tests tests/native_layouts_tests.cpp)
target_link_libraries(native-layouts-tests PRIVATE gma2port_ui)
target_compile_options(native-layouts-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-layouts COMMAND native-layouts-tests)
add_executable(color-picker-window-tests tests/color_picker_window_tests.cpp)
target_link_libraries(color-picker-window-tests PRIVATE gma2port_ui)
target_compile_options(color-picker-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME color-picker-window COMMAND color-picker-window-tests)
add_executable(control-window-tests tests/control_window_tests.cpp)
target_link_libraries(control-window-tests PRIVATE gma2port_ui)
target_compile_options(control-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME control-window COMMAND control-window-tests)
add_executable(system-window-tests tests/system_window_tests.cpp)
target_link_libraries(system-window-tests PRIVATE gma2port_ui)
target_compile_options(system-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME system-window COMMAND system-window-tests)
# Real vendor demos are optional and deliberately excluded from the public repo.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/gma2/demoshows/rpu demo show.show.gz")
 add_test(NAME console-vendor-demo COMMAND console-tests --vendor)
endif()

# Off Executor is checked against the OUTPUT, not against the reply: the old code put Off in
# the same branch as Select and answered ok=1 while changing nothing.
add_executable(off-executor-tests tests/off_executor_tests.cpp)
target_link_libraries(off-executor-tests PRIVATE gma2port_ui)
target_compile_options(off-executor-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME off-executor COMMAND off-executor-tests)

# A Mini Executor has three separate interactive zones. Treating the whole cell as one Go made the
# assign menu and the sequence editor unreachable.
add_executable(executor-zone-tests tests/executor_zone_tests.cpp)
target_link_libraries(executor-zone-tests PRIVATE gma2port_ui)
target_compile_options(executor-zone-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME executor-zone COMMAND executor-zone-tests)

# An encoder must read the fixtures' own values from the programmer, not a stored angle.
add_executable(encoder-tests tests/encoder_tests.cpp)
target_link_libraries(encoder-tests PRIVATE gma2port_ui)
target_compile_options(encoder-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME encoder-unit COMMAND encoder-tests)

# Screen switches are views, not commands, and the executor bank is not the page.
add_executable(screen-switch-tests tests/screen_switch_tests.cpp)
target_link_libraries(screen-switch-tests PRIVATE gma2port_ui)
target_compile_options(screen-switch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME screen-switch COMMAND screen-switch-tests)

# Store methods are different operations; each is asserted on the stored cue, not the reply.
add_executable(store-method-tests tests/store_method_tests.cpp)
target_link_libraries(store-method-tests PRIVATE gma2port_ui)
target_compile_options(store-method-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME store-method COMMAND store-method-tests)

# Update lights only when there is something to update; Goto is not Go.
add_executable(update-goto-tests tests/update_goto_tests.cpp)
target_link_libraries(update-goto-tests PRIVATE gma2port_ui)
target_compile_options(update-goto-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME update-goto COMMAND update-goto-tests)

# Sheet Options are per-window and per-sheet-type; the Channel Sheet is not the Fixture Sheet.
add_executable(sheet-options-tests tests/sheet_options_tests.cpp)
target_link_libraries(sheet-options-tests PRIVATE gma2port_ui)
target_compile_options(sheet-options-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME sheet-options COMMAND sheet-options-tests)

# The Setup tree follows the documented four columns, and never fakes a missing backend.
add_executable(setup-tree-tests tests/setup_tree_tests.cpp)
target_link_libraries(setup-tree-tests PRIVATE gma2port_ui)
target_compile_options(setup-tree-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME setup-tree COMMAND setup-tree-tests)

# Dialog lists come from the current show; an incomplete command is not an unknown command.
add_executable(command-dialogs-tests tests/command_dialogs_tests.cpp)
target_link_libraries(command-dialogs-tests PRIVATE gma2port_ui)
target_compile_options(command-dialogs-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME command-dialogs COMMAND command-dialogs-tests)

add_executable(executor-tests tests/executor_tests.cpp)
target_link_libraries(executor-tests PRIVATE gma2port_ui)
target_compile_options(executor-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME executor-unit COMMAND executor-tests)

add_executable(effect-tests tests/effect_tests.cpp)
target_link_libraries(effect-tests PRIVATE gma2port_ui)
target_compile_options(effect-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME effect-unit COMMAND effect-tests)

add_executable(show-save-tests tests/show_save_tests.cpp)
target_link_libraries(show-save-tests PRIVATE gma2port_ui)
target_compile_options(show-save-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME show-save-unit COMMAND show-save-tests)

add_executable(show-load-tests tests/show_load_tests.cpp)
target_link_libraries(show-load-tests PRIVATE gma2port_ui)
target_compile_definitions(show-load-tests PRIVATE GMA2_DEMO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/vendor/gma2/demoshows")
target_compile_options(show-load-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME show-load-unit COMMAND show-load-tests)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/gma2/demoshows/rpu demo show.show.gz")
 add_test(NAME show-load-vendor-demo COMMAND show-load-tests --vendor)
endif()

add_executable(patch-tests tests/patch_tests.cpp)
target_link_libraries(patch-tests PRIVATE gma2port_ui)
target_compile_options(patch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME patch-unit COMMAND patch-tests)

add_executable(sacn-tests tests/sacn_tests.cpp)
target_link_libraries(sacn-tests PRIVATE gma2port_ui)
target_compile_options(sacn-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME sacn-unit COMMAND sacn-tests)

add_executable(input-tests tests/input_tests.cpp)
target_link_libraries(input-tests PRIVATE gma2port_ui)
target_compile_options(input-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME input-unit COMMAND input-tests)

add_executable(discovery-tests tests/discovery_tests.cpp)
target_link_libraries(discovery-tests PRIVATE gma2port_ui)
target_compile_options(discovery-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME discovery-unit COMMAND discovery-tests)

add_executable(surface-tests tests/surface_tests.cpp)
target_link_libraries(surface-tests PRIVATE gma2port_ui)
target_compile_options(surface-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME surface-unit COMMAND surface-tests)

add_executable(console-layout-tests tests/console_layout_tests.cpp)
target_link_libraries(console-layout-tests PRIVATE gma2port_ui)
target_compile_options(console-layout-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME console-layout COMMAND console-layout-tests)

# Argument parsing, tested through the REAL binary. The defects it guards lived in main()'s
# own loop, so a unit test of a helper would have passed while the shipped program still
# rejected what its own desktop entry sends. Runs only when a show is supplied, because
# the launcher form needs a real file to open.
if(GMA2_TEST_SHOW)
  add_test(NAME cli-args
           COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_args_test.sh
                   $<TARGET_FILE:gma2-port> ${GMA2_TEST_SHOW})
endif()

# Installation: the port plus its show-inspection tool. The offscreen renderer and
# the test binaries are development artifacts and are not installed.
include(GNUInstallDirs)
install(TARGETS gma2-port RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS gma2-show RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/gma2port.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# The desktop entry names Icon=gma2port, so the icon has to be installed under that
# name. Without it the launcher shows a generic placeholder.
install(FILES packaging/gma2port.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/64x64/apps)
# Ship only an empty-library instruction, never users' or vendor fixture files.
install(FILES fixtures/README.md DESTINATION ${CMAKE_INSTALL_DATADIR}/gma2port/fixtures)

# Moving and resizing a working window (§A2) and the empty-workspace rule (§A5).
add_executable(window-layout-tests tests/window_layout_tests.cpp)
target_link_libraries(window-layout-tests PRIVATE gma2port_ui)
target_compile_options(window-layout-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME window-layout COMMAND window-layout-tests)
add_executable(logical-channel-tests tests/logical_channel_tests.cpp)
target_link_libraries(logical-channel-tests PRIVATE gma2port_ui)
target_compile_options(logical-channel-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME logical-channel-unit COMMAND logical-channel-tests)
add_executable(channel-group-tests tests/channel_group_tests.cpp)
target_link_libraries(channel-group-tests PRIVATE gma2port_ui)
target_compile_options(channel-group-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME channel-group-unit COMMAND channel-group-tests)
add_executable(view-store-tests tests/view_store_tests.cpp)
target_link_libraries(view-store-tests PRIVATE gma2port_ui)
target_compile_options(view-store-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME view-store COMMAND view-store-tests)
add_executable(view-store-io-tests tests/view_store_io_tests.cpp)
target_link_libraries(view-store-io-tests PRIVATE gma2port_ui)
target_compile_options(view-store-io-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME view-store-io COMMAND view-store-io-tests)
add_executable(attribute-calculator-tests tests/attribute_calculator_tests.cpp)
target_link_libraries(attribute-calculator-tests PRIVATE gma2port_ui)
target_compile_options(attribute-calculator-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME attribute-calculator COMMAND attribute-calculator-tests)
add_executable(color-picker-tests tests/color_picker_tests.cpp)
target_link_libraries(color-picker-tests PRIVATE gma2port_ui)
target_compile_options(color-picker-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME color-picker COMMAND color-picker-tests)
add_executable(scoped-preset-tests tests/scoped_preset_tests.cpp)
target_link_libraries(scoped-preset-tests PRIVATE gma2port_ui)
target_compile_options(scoped-preset-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME scoped-preset COMMAND scoped-preset-tests)


add_executable(console-patch-batch-tests tests/console_patch_batch_tests.cpp)
target_link_libraries(console-patch-batch-tests PRIVATE gma2port_ui)
target_compile_options(console-patch-batch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME console-patch-batch COMMAND console-patch-batch-tests)
add_executable(fixture-batch-patch-tests tests/patch_batch_tests.cpp)
target_link_libraries(fixture-batch-patch-tests PRIVATE gma2port_ui)
target_compile_options(fixture-batch-patch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME fixture-batch-patch COMMAND fixture-batch-patch-tests)

# FIX-15: Stage View is a real window backed by decoded show geometry.
add_executable(stage-view-tests tests/stage_view_tests.cpp)
target_link_libraries(stage-view-tests PRIVATE gma2port_ui)
target_compile_options(stage-view-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME stage-view COMMAND stage-view-tests)
add_executable(stage-3d-tests tests/stage_3d_tests.cpp)
target_link_libraries(stage-3d-tests PRIVATE gma2port_ui)
target_compile_options(stage-3d-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME stage-3d-render COMMAND stage-3d-tests)
add_executable(stage-3d-scene-tests tests/stage_3d_scene_tests.cpp)
target_link_libraries(stage-3d-scene-tests PRIVATE gma2port_ui)
target_compile_options(stage-3d-scene-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME stage-3d-live-scene COMMAND stage-3d-scene-tests)
add_executable(native-stage-positions-tests tests/native_stage_positions_tests.cpp)
target_link_libraries(native-stage-positions-tests PRIVATE gma2port_ui)
target_compile_options(native-stage-positions-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-stage-positions COMMAND native-stage-positions-tests)
add_executable(native-channel-attributes-tests tests/native_channel_attributes_tests.cpp)
target_link_libraries(native-channel-attributes-tests PRIVATE gma2port_ui)
target_compile_options(native-channel-attributes-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-channel-attributes COMMAND native-channel-attributes-tests)

# Fixture Sheet attribute columns (A/B #12): show attributes group into the desk's feature columns.
add_executable(attribute-columns-tests tests/attribute_columns_tests.cpp)
target_link_libraries(attribute-columns-tests PRIVATE gma2port_ui)
target_compile_options(attribute-columns-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME attribute-columns COMMAND attribute-columns-tests)

# Filter objects (§A3 Select Mask) and Feature Sort ordering. Takes the reference show directory as an
# optional argument; without it the measured cross-show checks are skipped and the contract checks run.
add_executable(filters-tests tests/filters_tests.cpp)
target_link_libraries(filters-tests PRIVATE gma2port_ui gma2_container)
target_compile_options(filters-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME filters COMMAND filters-tests)
# Against the vendored demo shows, the same files the other show tests use, so the measured cross-show
# checks run wherever the repo is complete.
if(EXISTS "${DEMO_DIR}/rpu demo show.show.gz")
  add_test(NAME filters-vendor-demos COMMAND filters-tests "${DEMO_DIR}")
endif()

# Per-cell editing by type (§B1-B3) and the DMX overlap rule.
add_executable(cell-edit-tests tests/cell_edit_tests.cpp)
target_link_libraries(cell-edit-tests PRIVATE gma2port_ui)
target_compile_options(cell-edit-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME cell-edit COMMAND cell-edit-tests)

# Pool cells respond to the current hardware command (§B4).
add_executable(pool-tests tests/pool_tests.cpp)
target_link_libraries(pool-tests PRIVATE gma2port_ui)
target_compile_options(pool-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME pool COMMAND pool-tests)

# The Masters screen shows real master values (§E).
add_executable(masters-tests tests/masters_tests.cpp)
target_link_libraries(masters-tests PRIVATE gma2port_ui)
target_compile_options(masters-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME masters COMMAND masters-tests)

# Playback Big / Small / Action Buttons are three window types, not one universal table (§A8).
add_executable(playback-window-tests tests/playback_window_tests.cpp)
target_link_libraries(playback-window-tests PRIVATE gma2port_ui)
target_compile_options(playback-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME playback-window COMMAND playback-window-tests)
add_executable(backup-tests tests/backup_tests.cpp)
target_link_libraries(backup-tests PRIVATE gma2port_ui)
target_compile_options(backup-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME backup-workflow COMMAND backup-tests)

add_executable(fixture-library-tests tests/fixture_library_tests.cpp)
target_link_libraries(fixture-library-tests PRIVATE gma2port_ui)
target_compile_options(fixture-library-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME fixture-library COMMAND fixture-library-tests)
add_executable(fixture-instance-import-tests tests/fixture_instance_import_tests.cpp)
target_link_libraries(fixture-instance-import-tests PRIVATE gma2port_ui)
target_compile_options(fixture-instance-import-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME fixture-instance-import COMMAND fixture-instance-import-tests)
add_executable(fixture-catalog-tests tests/fixture_catalog_tests.cpp)
target_link_libraries(fixture-catalog-tests PRIVATE gma2port_ui)
target_compile_options(fixture-catalog-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME fixture-catalog COMMAND fixture-catalog-tests)
add_executable(fixture-profile-registry-tests tests/fixture_profile_registry_tests.cpp)
target_link_libraries(fixture-profile-registry-tests PRIVATE gma2port_ui)
target_compile_options(fixture-profile-registry-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME fixture-profile-registry COMMAND fixture-profile-registry-tests)
add_executable(imported-profile-tests tests/imported_profile_tests.cpp)
target_link_libraries(imported-profile-tests PRIVATE gma2port_ui)
target_compile_options(imported-profile-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME imported-profile COMMAND imported-profile-tests)

add_executable(session-dispatch-tests tests/session_dispatch_tests.cpp)
target_link_libraries(session-dispatch-tests PRIVATE gma2port_ui)
target_compile_options(session-dispatch-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME session-dispatch COMMAND session-dispatch-tests)


add_executable(dmx-sheet-tests tests/dmx_sheet_tests.cpp)
target_link_libraries(dmx-sheet-tests PRIVATE gma2port_ui)
target_compile_options(dmx-sheet-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME dmx-sheet COMMAND dmx-sheet-tests)
add_executable(readout-tests tests/readout_tests.cpp)
target_link_libraries(readout-tests PRIVATE gma2port_ui)
target_compile_options(readout-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME readout COMMAND readout-tests)

add_executable(channel-sheet-tests tests/channel_sheet_tests.cpp)
target_link_libraries(channel-sheet-tests PRIVATE gma2port_ui)
target_compile_options(channel-sheet-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME channel-sheet COMMAND channel-sheet-tests)

# §F4: every hard key must perform its INTENDED action, not merely change pixels.
add_executable(button-audit-tests tests/button_audit_tests.cpp)
target_link_libraries(button-audit-tests PRIVATE gma2port_ui)
target_compile_options(button-audit-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME button-audit COMMAND button-audit-tests)
add_executable(presets-tests tests/presets_tests.cpp)
target_link_libraries(presets-tests PRIVATE gma2port_ui)
target_compile_options(presets-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME presets-unit COMMAND presets-tests)

# Self-contained round-trip and safety checks: no vendor files or output device.
add_executable(independent-show-tests tests/independent_show_tests.cpp)
target_link_libraries(independent-show-tests PRIVATE gma2port_ui)
target_compile_options(independent-show-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME independent-show-unit COMMAND independent-show-tests)

add_test(NAME independent-cli COMMAND ${CMAKE_COMMAND}
 -DPORT=$<TARGET_FILE:gma2-port>
 -DOFFSCREEN=$<TARGET_FILE:gma2-port-offscreen>
 -DQA_ROOT=${CMAKE_CURRENT_BINARY_DIR}
 -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/independent_cli.cmake)

add_executable(executor-functions-tests tests/executor_functions_tests.cpp)
target_link_libraries(executor-functions-tests PRIVATE gma2port_ui)
target_compile_options(executor-functions-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME executor-functions-unit COMMAND executor-functions-tests)

# Synthetic native-shaped container exercises both actual executable entrypoints.
find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME session-dispatch-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/session_dispatch_entrypoint.py
        $<TARGET_FILE:gma2-port-offscreen>)

    add_test(NAME fixture-library-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixture_library_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)
    add_test(NAME stage-3d-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/stage_3d_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)

    add_test(NAME storage-safety-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/storage_safety_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)
    add_test(NAME command-safety-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/command_safety_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)
    add_test(NAME native-preset-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/native_preset_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)
    add_test(NAME native-layout-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/native_layout_entrypoint.py $<TARGET_FILE:gma2-port-offscreen>)
    add_test(NAME native-patch-entrypoint COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_CURRENT_SOURCE_DIR}/tests/native_patch_entrypoint.py
        $<TARGET_FILE:gma2-port> $<TARGET_FILE:gma2-port-offscreen>)
endif()

add_executable(native-view-import-tests tests/native_view_import_tests.cpp)
target_link_libraries(native-view-import-tests PRIVATE gma2port_ui)
target_compile_options(native-view-import-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-view-import COMMAND native-view-import-tests)
add_executable(native-view-projection-tests tests/native_view_projection_tests.cpp)
target_link_libraries(native-view-projection-tests PRIVATE gma2port_ui)
target_compile_options(native-view-projection-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-view-projection COMMAND native-view-projection-tests)
add_executable(native-executor-show-tests tests/native_executor_show_tests.cpp)
target_link_libraries(native-executor-show-tests PRIVATE gma2port_ui)
target_compile_options(native-executor-show-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-executor-show COMMAND native-executor-show-tests)
add_executable(native-executor-import-tests tests/native_executor_import_tests.cpp)
target_link_libraries(native-executor-import-tests PRIVATE gma2port_ui)
target_compile_options(native-executor-import-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME native-executor-import COMMAND native-executor-import-tests)

add_executable(page-window-tests tests/page_window_tests.cpp)
target_link_libraries(page-window-tests PRIVATE gma2port_ui)
target_compile_options(page-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME page-window COMMAND page-window-tests)

add_executable(smart-window-tests tests/smart_window_tests.cpp)
target_link_libraries(smart-window-tests PRIVATE gma2port_ui)
target_compile_options(smart-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME smart-window COMMAND smart-window-tests)

add_executable(help-window-tests tests/help_window_tests.cpp)
target_link_libraries(help-window-tests PRIVATE gma2port_ui)
target_compile_options(help-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME help-window COMMAND help-window-tests)

add_executable(camera-pool-tests tests/camera_pool_tests.cpp)
target_link_libraries(camera-pool-tests PRIVATE gma2port_ui)
target_compile_options(camera-pool-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME camera-pool COMMAND camera-pool-tests)

add_executable(form-pool-tests tests/form_pool_tests.cpp)
target_link_libraries(form-pool-tests PRIVATE gma2port_ui)
target_compile_options(form-pool-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME form-pool COMMAND form-pool-tests)

add_executable(camera-form-io-tests tests/camera_form_io_tests.cpp)
target_link_libraries(camera-form-io-tests PRIVATE gma2port_ui)
target_compile_options(camera-form-io-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME camera-form-io COMMAND camera-form-io-tests)

add_executable(selection-pools-tests tests/selection_pools_tests.cpp)
target_link_libraries(selection-pools-tests PRIVATE gma2port_ui)
target_compile_options(selection-pools-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME selection-pools COMMAND selection-pools-tests)

add_executable(selection-pool-windows-tests tests/selection_pool_windows_tests.cpp)
target_link_libraries(selection-pool-windows-tests PRIVATE gma2port_ui)
target_compile_options(selection-pool-windows-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME selection-pool-windows COMMAND selection-pool-windows-tests)

add_executable(selection-pools-io-tests tests/selection_pools_io_tests.cpp)
target_link_libraries(selection-pools-io-tests PRIVATE gma2port_ui)
target_compile_options(selection-pools-io-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME selection-pools-io COMMAND selection-pools-io-tests)

add_executable(selection-pool-console-tests tests/selection_pool_console_tests.cpp)
target_link_libraries(selection-pool-console-tests PRIVATE gma2port_ui)
target_compile_options(selection-pool-console-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME selection-pool-console COMMAND selection-pool-console-tests)

add_executable(timecode-store-tests tests/timecode_store_tests.cpp)
target_link_libraries(timecode-store-tests PRIVATE gma2port_ui)
target_compile_options(timecode-store-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME timecode-store COMMAND timecode-store-tests)

add_executable(timecode-window-tests tests/timecode_window_tests.cpp)
target_link_libraries(timecode-window-tests PRIVATE gma2port_ui)
target_compile_options(timecode-window-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME timecode-window COMMAND timecode-window-tests)

add_executable(timecode-console-tests tests/timecode_console_tests.cpp)
target_link_libraries(timecode-console-tests PRIVATE gma2port_ui)
target_compile_options(timecode-console-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME timecode-console COMMAND timecode-console-tests)

add_executable(camera-form-console-tests tests/camera_form_console_tests.cpp)
target_link_libraries(camera-form-console-tests PRIVATE gma2port_ui)
target_compile_options(camera-form-console-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME camera-form-console COMMAND camera-form-console-tests)

add_executable(stage5-ui-tests tests/stage5_ui_tests.cpp)
target_link_libraries(stage5-ui-tests PRIVATE gma2port_ui)
target_compile_options(stage5-ui-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME stage5-ui COMMAND stage5-ui-tests)
add_executable(timecode-show-tests tests/timecode_show_tests.cpp)
target_link_libraries(timecode-show-tests PRIVATE gma2port_ui)
target_compile_options(timecode-show-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
add_test(NAME timecode-show COMMAND timecode-show-tests)

# Stage6 independent native window/object semantics and actual shared-console gates.
foreach(unit agenda_media_io agenda_window auxiliary_pools_io channel_page console_programming_access
             device_window group_master image_timer_pool layout_image local_pcm_source master_window
             matricks_router media_preview native_master_assignments native_widget_settings plugin_pool
             sound_input_window stage6_agenda_console stage6_show_state stage6_window_state stage6_timer_pool_ui stage6_programming_console stage6_group_master_console stage6_empty_native_show world_access_router)
  string(REPLACE "_" "-" name "${unit}")
  add_executable(${name}-tests tests/${unit}_tests.cpp)
  target_link_libraries(${name}-tests PRIVATE gma2port_ui)
  target_compile_options(${name}-tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -UNDEBUG)
  add_test(NAME ${name} COMMAND ${name}-tests)
endforeach()
