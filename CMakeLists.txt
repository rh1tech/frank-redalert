# Modified for frank-redalert (RP2350 port), 2026. Changes are marked "frank-ra:".
cmake_minimum_required(VERSION 3.12)

# frank-ra: a FRANK board (-DFRANK_BOARD=M2, NA, NB...): frank-sdk's board
# code (FRANK/board.cmake) brings the Pico SDK in
if(FRANK_BOARD)
    include(FRANK/board.cmake)
elseif(PICO_SDK_PATH)
    include(PICOLIB/pico_sdk_import.cmake)
endif()

if(PICO_SDK_PATH)
    project(CnCRedAlert C CXX ASM)
    pico_sdk_init()
else()
    project(CnCRedAlert)
endif()

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(
        /wd4996 # yes, this code is old and uses "unsafe" functions
        /wd4068 /wd4081 # old #pragmas for another compiler
        /wd4661 # missing template definitions, 10000s of these
    )
else()
    # for noise
    add_compile_options(-Wno-write-strings)
    # workarounds
    add_compile_definitions(__cdecl= __far= __stdcall= cdecl= far=)
endif()

add_compile_definitions(WIN32) # hopefully easier than DOS
add_compile_definitions(FRANK_RA) # frank-ra: our changes (#ifdef FRANK_RA)


add_subdirectory(port)

if(FRANK_BOARD)
    # frank-ra: frank-sdk and the board layer on it (FRANK/)
    add_subdirectory(${FRANK_SDK_PATH} frank-sdk)
    add_subdirectory(FRANK)
    add_subdirectory(PICOLIB)
elseif(PICO_SDK_PATH)
    add_subdirectory(PICOLIB)
else()
    add_subdirectory(SDLLIB)
endif()

add_subdirectory(WINVQ)

add_subdirectory(RA)

if(NOT FRANK_BOARD) # frank-ra: Red Alert only on the FRANK boards
    add_subdirectory(TD)
endif()
