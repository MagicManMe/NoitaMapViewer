cmake_minimum_required(VERSION 3.28)
project(NoitaMapViewer)

set(CMAKE_CXX_STANDARD 23)

find_package(SFML REQUIRED system window graphics)
find_package(PNG REQUIRED)

include_directories(.)

add_executable(NoitaMapViewer
        aes.h
        aes.cpp
        fastlz.h
        fastlz.c
        binops.h
        biomes.h
        chunks.h
        edit.h
        file_access.h
        materials.h
        mods.h
        png_petri.h
        pngutils.h
        streaminfo.h
        wak.h
        winapi_wrappers.h
        main.cpp)

target_link_libraries(NoitaMapViewer
        sfml-graphics sfml-system sfml-window
        PNG::PNG
        )

# Standalone unit test for the material parser + inheritance resolution.
# Runs against fixtures in testdata/ and needs no data.wak. Run from project root.
add_executable(mat_parse_test
        tests/mat_parse_test.cpp
        aes.cpp
        fastlz.c)
target_link_libraries(mat_parse_test
        sfml-graphics sfml-system sfml-window
        PNG::PNG
        )

# End-to-end test against a real Noita install (skips if not found).
add_executable(mod_integration_test
        tests/mod_integration_test.cpp
        aes.cpp
        fastlz.c)
target_link_libraries(mod_integration_test
        sfml-graphics sfml-system sfml-window
        PNG::PNG
        )
