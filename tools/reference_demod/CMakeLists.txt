# The reference IEC 60857/60856 demodulator: a decoder written from the
# standards alone, the independent check that ld-creator's RF carries the
# standard's signal (TESTING.md, "Independent verification"). It shares no
# code with ld-creator: it links only third-party libraries, never
# ld_creator_core.

pkg_check_modules(FFTW3 REQUIRED IMPORTED_TARGET fftw3)

add_library(reference_demod_core STATIC
    src/audio_demodulator.cpp
    src/file_io.cpp
    src/laservision_standard.cpp
    src/numeric.cpp
    src/readout_inverse.cpp
    src/spectrum.cpp
    src/video_demodulator.cpp
)

target_include_directories(reference_demod_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

find_package(Threads REQUIRED)

target_link_libraries(reference_demod_core
    PUBLIC
        Threads::Threads
    PRIVATE
        PkgConfig::FFTW3
        PkgConfig::FLAC
        SQLite::SQLite3
)

add_executable(reference-demod
    src/main.cpp
)

target_link_libraries(reference-demod
    PRIVATE
        reference_demod_core
)

install(TARGETS reference-demod RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
