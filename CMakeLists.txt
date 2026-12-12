cmake_minimum_required(VERSION 3.20)

# Builds must be out of source. An in-source configure scatters CMakeCache.txt,
# CMakeFiles/ and generated headers through the tree, and a later out-of-source
# configure then silently picks up the stale cache. Refuse it up front.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "In-source builds are not supported. Configure into a separate build "
        "directory, e.g.:\n"
        "  cmake -S . -B build -G Ninja\n"
        "Remove the CMakeCache.txt and CMakeFiles/ just created in the source "
        "tree first.")
endif()

project(ld-creator VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# RF modulation is compute bound, so an unoptimised default build is never what
# a developer wants. Single-config generators (Makefiles, plain Ninja) leave
# CMAKE_BUILD_TYPE empty unless told otherwise, which compiles with no -O flag
# at all; default those to Release. Multi-config generators (Ninja Multi-Config,
# Visual Studio, Xcode) pick the configuration at build time and are left alone.
get_property(LD_CREATOR_MULTI_CONFIG_GENERATOR GLOBAL
    PROPERTY GENERATOR_IS_MULTI_CONFIG)

if(LD_CREATOR_MULTI_CONFIG_GENERATOR)
    message(STATUS "Build type: selected per build by the multi-config generator")
else()
    if(NOT CMAKE_BUILD_TYPE)
        set(CMAKE_BUILD_TYPE "Release" CACHE STRING
            "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
    endif()
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        Debug Release RelWithDebInfo MinSizeRel)
    message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
endif()

# Export compile_commands.json for IDE tooling (clangd, VS Code cpptools).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Version string: PROJECT_VERSION_OVERRIDE (e.g. from a Nix build) wins,
# otherwise the short git commit hash with a "-dirty" suffix when the working
# tree has uncommitted changes.
if(DEFINED PROJECT_VERSION_OVERRIDE)
    set(LD_CREATOR_VERSION "${PROJECT_VERSION_OVERRIDE}")
else()
    find_package(Git QUIET)
    set(GIT_COMMIT_HASH "unknown")
    if(GIT_FOUND)
        execute_process(
            COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_COMMIT_HASH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
        if(GIT_COMMIT_HASH STREQUAL "")
            set(GIT_COMMIT_HASH "unknown")
        else()
            execute_process(
                COMMAND ${GIT_EXECUTABLE} diff-index --quiet HEAD --
                WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
                RESULT_VARIABLE GIT_DIRTY
                ERROR_QUIET
            )
            if(NOT GIT_DIRTY EQUAL 0)
                set(GIT_COMMIT_HASH "${GIT_COMMIT_HASH}-dirty")
            endif()
        endif()
    endif()
    set(LD_CREATOR_VERSION "${GIT_COMMIT_HASH}")
endif()
message(STATUS "ld-creator version: ${LD_CREATOR_VERSION}")

configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ld_creator_version.h.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/ld_creator_version.h
    @ONLY
)

# The test suites are a development and CI concern. Packaging builds may turn
# them off so neither Google Test nor the test sources are needed to produce the
# shipped binary.
option(LD_CREATOR_BUILD_TESTS "Build the unit and functional test suites" ON)

find_package(spdlog REQUIRED)
# CVBS metadata sidecars (.meta) are SQLite databases (CVBS file format
# specification, docs-tech/cvbs-file-format-specification).
find_package(SQLite3 REQUIRED)
# Project files are YAML, as in videosynth.
find_package(yaml-cpp REQUIRED)
# The .ddd.flac RF output (S14). 1.5.0 or later encodes on several threads.
# Found through pkg-config: FLAC's CMake package also requires Ogg, which
# only its Ogg FLAC needs.
find_package(PkgConfig REQUIRED)
pkg_check_modules(FLAC REQUIRED IMPORTED_TARGET flac>=1.5)

# yaml-cpp 0.8 exports the namespaced target; older packages define only the
# bare name, which reaches the linker as "-lyaml-cpp" and resolves only if the
# library sits in a directory already being searched. Link the imported target
# where it exists.
if(TARGET yaml-cpp::yaml-cpp)
    set(LD_CREATOR_YAML_CPP_TARGET yaml-cpp::yaml-cpp)
else()
    set(LD_CREATOR_YAML_CPP_TARGET yaml-cpp)
endif()

if(LD_CREATOR_BUILD_TESTS)
    find_package(GTest REQUIRED)
endif()

# Core library: everything except the CLI entry point, so the test suites link
# the same code the application runs. Add new sources here as modules land
# (see docs-tech/design/high-level-design.md, "Module layout").
add_library(ld_creator_core
    src/audio_compressor/audio_compressor.cpp
    src/audio_input/audio_input.cpp
    src/audio_pre_emphasis/audio_pre_emphasis.cpp
    src/audio_subcarrier_modulator/audio_subcarrier_modulator.cpp
    src/carrier_diagnostic/carrier_diagnostic_renderer.cpp
    src/cli/command_line.cpp
    src/cvbs_input/cvbs_metadata.cpp
    src/cvbs_input/cvbs_video_input.cpp
    src/diagnostics/byte_sink.cpp
    src/diagnostics/tap_writer.cpp
    src/disc_cutter/cutting_trajectory.cpp
    src/disc_cutter/disc_cutter.cpp
    src/disc_replicator/defect_map.cpp
    src/disc_replicator/disc_replicator.cpp
    src/disc_replicator/rot_map.cpp
    src/dsp/counter_noise.cpp
    src/dsp/edge_response_table.cpp
    src/dsp/fft.cpp
    src/dsp/fir_response.cpp
    src/dsp/gauss_legendre.cpp
    src/dsp/hermitian_eigen.cpp
    src/dsp/kaiser_window.cpp
    src/dsp/linear_solver.cpp
    src/dsp/monotone_cubic.cpp
    src/dsp/portable_math.cpp
    src/dsp/response_fir.cpp
    src/dsp/spur_lines.cpp
    src/efm_input/efm_index.cpp
    src/efm_input/efm_input.cpp
    src/efm_signal_shaper/efm_low_pass.cpp
    src/efm_signal_shaper/efm_signal_shaper.cpp
    src/fm_phase_modulator/fm_phase_modulator.cpp
    src/group_delay_predistorter/group_delay_predistorter.cpp
    src/optical_readout/defect_reflectivity.cpp
    src/optical_readout/edge_sum_renderer.cpp
    src/optical_readout/multi_track_renderer.cpp
    src/optical_readout/optical_readout.cpp
    src/optical_readout/phase_pit_optics.cpp
    src/optical_readout/phase_pit_renderer.cpp
    src/optical_readout/readout_kernel.cpp
    src/optical_readout/readout_noise.cpp
    src/optical_readout/readout_optics.cpp
    src/optical_readout/readout_transfer.cpp
    src/optical_readout/rot_noise.cpp
    src/optical_readout/spot_samples.cpp
    src/optical_readout/tracking_nodes.cpp
    src/pipeline/audio_chain.cpp
    src/pipeline/carrier_diagnostic_run.cpp
    src/pipeline/disc_run.cpp
    src/pipeline/dropout_truth.cpp
    src/pipeline/playback_truth.cpp
    src/pipeline/run_chain.cpp
    src/pipeline/run_setup.cpp
    src/playback_mechanics/playback_mechanics.cpp
    src/playback_mechanics/playback_schedule.cpp
    src/playback_mechanics/time_base_spectrum.cpp
    src/player_front_end/player_front_end.cpp
    src/project/number_format.cpp
    src/project/project_loader.cpp
    src/project/project_parser.cpp
    src/project/project_validator.cpp
    src/project/resolved_project.cpp
    src/project/sha256.cpp
    src/recording_limiter/recording_limiter.cpp
    src/recording_signal_combiner/recording_signal_combiner.cpp
    src/rf_capture/capture_filter.cpp
    src/rf_capture/capture_quantiser.cpp
    src/rf_capture/rf_capture.cpp
    src/rf_sample_writer/ddd_flac_word_sink.cpp
    src/rf_sample_writer/rf_sample_writer.cpp
    src/standards/standard_timing.cpp
    src/video_pre_emphasis/video_pre_emphasis.cpp
    src/video_rate_converter/video_rate_converter.cpp
)

# The RF must be byte-identical on every host (docs-tech/design/
# high-level-design.md §2.3). Contracting a*b+c into a fused multiply-add
# changes the rounding, and compilers decide that differently per target, so
# it is turned off for the model's code.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(ld_creator_core PRIVATE -ffp-contract=off)
endif()

target_include_directories(ld_creator_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(ld_creator_core
    PUBLIC
        spdlog::spdlog
        SQLite::SQLite3
    PRIVATE
        ${LD_CREATOR_YAML_CPP_TARGET}
        PkgConfig::FLAC
)

add_executable(ld-creator
    src/main.cpp
)

target_include_directories(ld-creator
    PRIVATE
        ${CMAKE_CURRENT_BINARY_DIR}/generated
)

target_link_libraries(ld-creator
    PRIVATE
        ld_creator_core
)

include(GNUInstallDirs)
install(TARGETS ld-creator RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# The reference demodulator (tools/reference_demod): built alongside, sharing
# no code with ld-creator.
add_subdirectory(tools/reference_demod)

if(LD_CREATOR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# The clang-format gate is a dev/CI check. Packaging builds turn it off: the
# formatter available there is an unrelated version whose output differs, and a
# style difference must not fail a release build.
option(LD_CREATOR_ENABLE_CLANG_FORMAT
    "Run clang-format checks as part of the build" ON)

if(LD_CREATOR_ENABLE_CLANG_FORMAT)
    find_program(CLANG_FORMAT_EXE NAMES clang-format)
else()
    set(CLANG_FORMAT_EXE "")
    message(STATUS "clang-format disabled (LD_CREATOR_ENABLE_CLANG_FORMAT=OFF)")
endif()

if(CLANG_FORMAT_EXE)
    file(GLOB_RECURSE ALL_FORMAT_SOURCES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.h"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/*.h"
    )

    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/clang-format-stamps")

    set(FORMAT_STAMPS)
    foreach(source IN LISTS ALL_FORMAT_SOURCES)
        file(RELATIVE_PATH rel_source "${CMAKE_CURRENT_SOURCE_DIR}" "${source}")
        string(REPLACE "/" "_" stamp_name "${rel_source}")
        string(REPLACE "." "_" stamp_name "${stamp_name}")
        set(stamp "${CMAKE_CURRENT_BINARY_DIR}/clang-format-stamps/${stamp_name}.stamp")
        add_custom_command(
            OUTPUT "${stamp}"
            COMMAND ${CLANG_FORMAT_EXE} --dry-run --Werror "${source}"
            COMMAND ${CMAKE_COMMAND} -E touch "${stamp}"
            DEPENDS "${source}"
            COMMENT "clang-format: ${rel_source}"
            VERBATIM
        )
        list(APPEND FORMAT_STAMPS "${stamp}")
    endforeach()

    add_custom_target(clang_format_check ALL DEPENDS ${FORMAT_STAMPS})
    add_dependencies(ld_creator_core clang_format_check)
    add_dependencies(reference_demod_core clang_format_check)
elseif(LD_CREATOR_ENABLE_CLANG_FORMAT)
    message(STATUS "clang-format not found — format checks disabled")
endif()

# clang-tidy runs as part of the build for local development and CI, where the
# dev shell supplies a matching, wrapped clang-tools. The package build (nix
# build / nix run) must leave this OFF: its sandbox only exposes the stdenv's
# unwrapped clang-tidy, which cannot resolve libc++ headers.
option(LD_CREATOR_ENABLE_CLANG_TIDY
    "Run clang-tidy static analysis as part of the build" ON)

if(LD_CREATOR_ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy)

    if(CLANG_TIDY_EXE)
        set_target_properties(ld_creator_core ld-creator
            reference_demod_core reference-demod
            ${ld_creator_test_targets}
            PROPERTIES CXX_CLANG_TIDY "${CLANG_TIDY_EXE}"
        )
    else()
        message(STATUS "clang-tidy not found — static analysis disabled")
    endif()
else()
    message(STATUS "clang-tidy disabled (LD_CREATOR_ENABLE_CLANG_TIDY=OFF)")
endif()
