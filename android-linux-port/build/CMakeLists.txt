# ============================================================================
# granny-fixes: Granny 2.9.12 static library for
#   - Win64 (MSVC x64)          -> granny2_static_x64.lib
#   - Android arm64-v8a (NDK)   -> libgranny2_static_arm64.a
#   - Linux x86-64 (GCC, clang) -> libgranny2_static_linux_x64.a
#
# Not part of the Granny SDK. SPDX-License-Identifier: MIT
#
#   cmake -S <this folder> -B <build folder> -DGRANNY_SOURCE_DIR=<granny>/source
#         [-DGRANNY_OUTPUT_DIR=<where the library goes>]
#
# Android needs granny_arm64.patch applied to the SDK. Win64 needs
# granny_msvc.patch with recent Windows SDKs and conforming compilers. Linux
# x86-64 needs no patch (granny_arm64.patch is harmless there). See ../README.md.
# ============================================================================
cmake_minimum_required(VERSION 3.15...3.31)
project(granny2_static CXX C)

set(GRANNY_SOURCE_DIR "" CACHE PATH "The 'source' folder of the Granny 2.9.12 SDK (granny_*.cpp)")
set(GRANNY_OUTPUT_DIR "${CMAKE_BINARY_DIR}/lib" CACHE PATH "Where the static library is written")

if(NOT GRANNY_SOURCE_DIR OR NOT EXISTS "${GRANNY_SOURCE_DIR}/granny_file.cpp")
    message(FATAL_ERROR
        "GRANNY_SOURCE_DIR must point to the 'source' folder of the Granny 2.9.12 SDK "
        "(the folder with granny_file.cpp). Current value: '${GRANNY_SOURCE_DIR}'")
endif()
get_filename_component(GRANNY_ROOT "${GRANNY_SOURCE_DIR}" ABSOLUTE)
get_filename_component(PORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

# ----------------------------------------------------------------------------
# SDK files that are neither .cpp nor .h. Without them the build fails with
# unclear errors, so stop early. Some source packages ship only .cpp and .h.
# ----------------------------------------------------------------------------
set(GRANNY_REQUIRED_FILES
    granny_contain.inl
    contain.inl
    sort.inl
    granny_generic_deformer_wrapper.inl
    granny_generic_deformers.inl)
set(GRANNY_MISSING_FILES "")
foreach(F ${GRANNY_REQUIRED_FILES})
    if(NOT EXISTS "${GRANNY_ROOT}/${F}")
        list(APPEND GRANNY_MISSING_FILES "${F}")
    endif()
endforeach()
if(GRANNY_MISSING_FILES)
    message(FATAL_ERROR
        "These Granny SDK files are missing from ${GRANNY_ROOT}:\n"
        "  ${GRANNY_MISSING_FILES}\n"
        "Copy them from the SDK sources (they sit next to the granny_*.cpp files).")
endif()

# Common sources: every .cpp and .c of the source root. The .c files are the
# shared RAD sources (arithbit, radlz, binktc, ...) that decompress Oodle1 and
# Bink data: without them the library builds but programs do not link.
file(GLOB GRANNY_CORE_CPP "${GRANNY_ROOT}/*.cpp")
file(GLOB GRANNY_CORE_C   "${GRANNY_ROOT}/*.c")
if(NOT GRANNY_CORE_C)
    message(WARNING
        "No .c files in ${GRANNY_ROOT}.\n"
        "LZ_decompress / ArithBits* / *_BinkTC (Oodle1 and Bink decompression) live in "
        "the shared RAD C sources (arithbit, radlz, binktc, ...). Without them the "
        "library builds, but programs using it will not link.")
endif()

# ----------------------------------------------------------------------------
# Platform layer
# ----------------------------------------------------------------------------
# POSIX layer (this repository) plus the portable ANSI implementations that the
# SDK already ships in wiiu/ and winxx/win64/.
set(GRANNY_POSIX_SOURCES
    "${PORT_ROOT}/posix/posix_granny_file_reader.cpp"
    "${PORT_ROOT}/posix/posix_granny_system_clock.cpp"
    "${PORT_ROOT}/posix/posix_granny_threads.cpp"
    "${PORT_ROOT}/posix/posix_rrAtomics.cpp"
    "${GRANNY_ROOT}/wiiu/ansi_granny_assert.cpp"
    "${GRANNY_ROOT}/wiiu/ansi_granny_file_operations.cpp"
    "${GRANNY_ROOT}/wiiu/ansi_granny_file_writer.cpp"
    "${GRANNY_ROOT}/wiiu/ansi_granny_memory.cpp"
    "${GRANNY_ROOT}/wiiu/ansi_granny_std.cpp"
    "${GRANNY_ROOT}/winxx/win64/ansi_granny_accelerated_deformers.cpp"
    "${GRANNY_ROOT}/winxx/win64/ansi_granny_bone_operations.cpp"
    "${GRANNY_ROOT}/winxx/win64/ansi_granny_matrix_operations.cpp"
    # Public API (Granny* functions): the same on every platform.
    "${GRANNY_ROOT}/winxx/win64/granny.cpp")
# winxx/win64 first, for the public granny.h (wiiu/ has its own granny.h);
# wiiu/ for ansi_granny_std.h.
set(GRANNY_POSIX_INCLUDES "${GRANNY_ROOT}/winxx/win64" "${GRANNY_ROOT}/wiiu")

if(ANDROID)
    if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
        message(FATAL_ERROR "Only arm64-v8a is supported (ANDROID_ABI=${ANDROID_ABI}).")
    endif()
    set(GRANNY_PLATFORM_SOURCES ${GRANNY_POSIX_SOURCES})
    set(GRANNY_PLATFORM_INCLUDES ${GRANNY_POSIX_INCLUDES})
    set(GRANNY_OUTPUT_NAME "granny2_static_arm64")

elseif(WIN32)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Only Win64 (x64) is supported: use the 'x64 Native Tools' prompt.")
    endif()

    file(GLOB GRANNY_WINXX_CPP "${GRANNY_ROOT}/winxx/*.cpp")
    file(GLOB GRANNY_WIN64_CPP "${GRANNY_ROOT}/winxx/win64/*.cpp")
    # Atomics. Default: RAD's own winxx/win32_rrAtomics.cpp (it has x64
    # intrinsic branches); winxx/win64/win64_rrAtomics_x64.asm, if the package
    # has it, is assembled as in the SDK (with recent MSVC it is only needed by
    # old compilers, for rrAtomicCAS128). winxx/win64/win64_rrAtomics.cpp only
    # holds comments and is excluded. With -DGRANNY_INTRINSIC_ATOMICS=ON the
    # intrinsics-only ../win64/win64_rrAtomics_msvc.cpp is used instead.
    option(GRANNY_INTRINSIC_ATOMICS "Use win64_rrAtomics_msvc.cpp instead of RAD's atomics" OFF)
    list(FILTER GRANNY_WINXX_CPP EXCLUDE REGEX "rrAtomics\\.cpp$")
    list(FILTER GRANNY_WIN64_CPP EXCLUDE REGEX "rrAtomics\\.cpp$")
    set(GRANNY_PLATFORM_SOURCES ${GRANNY_WINXX_CPP} ${GRANNY_WIN64_CPP})
    if(GRANNY_INTRINSIC_ATOMICS)
        list(APPEND GRANNY_PLATFORM_SOURCES "${PORT_ROOT}/win64/win64_rrAtomics_msvc.cpp")
    else()
        list(APPEND GRANNY_PLATFORM_SOURCES "${GRANNY_ROOT}/winxx/win32_rrAtomics.cpp")
        if(MSVC AND EXISTS "${GRANNY_ROOT}/winxx/win64/win64_rrAtomics_x64.asm")
            enable_language(ASM_MASM)
            list(APPEND GRANNY_PLATFORM_SOURCES "${GRANNY_ROOT}/winxx/win64/win64_rrAtomics_x64.asm")
        endif()
    endif()
    set(GRANNY_PLATFORM_INCLUDES "${GRANNY_ROOT}/winxx/win64" "${GRANNY_ROOT}/winxx")
    set(GRANNY_OUTPUT_NAME "granny2_static_x64")

elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR
            "On Linux only x86-64 is supported (CMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}). "
            "Linux arm64 needs more processor detection than granny_arm64.patch provides.")
    endif()
    set(GRANNY_PLATFORM_SOURCES ${GRANNY_POSIX_SOURCES})
    set(GRANNY_PLATFORM_INCLUDES ${GRANNY_POSIX_INCLUDES})
    set(GRANNY_OUTPUT_NAME "granny2_static_linux_x64")

else()
    message(FATAL_ERROR "Unsupported platform: this CMakeLists builds Win64, Android arm64-v8a and Linux x86-64.")
endif()

if(MSVC)
    # CMake puts /GR in the default flags: remove it, otherwise every file
    # prints warning D9025 (/GR overridden by /GR-).
    string(REGEX REPLACE "/GR( |$)" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

add_library(granny2_static STATIC
    ${GRANNY_CORE_CPP}
    ${GRANNY_CORE_C}
    ${GRANNY_PLATFORM_SOURCES})

set_target_properties(granny2_static PROPERTIES
    OUTPUT_NAME "${GRANNY_OUTPUT_NAME}"
    ARCHIVE_OUTPUT_DIRECTORY "${GRANNY_OUTPUT_DIR}"
    # 2012 code: it uses 'register' and other things removed in C++17.
    CXX_STANDARD 11
    CXX_STANDARD_REQUIRED OFF
    CXX_EXTENSIONS ON
    POSITION_INDEPENDENT_CODE ON)

target_include_directories(granny2_static PRIVATE
    "${GRANNY_ROOT}"
    ${GRANNY_PLATFORM_INCLUDES})

# Programs using the library must define BUILDING_GRANNY_STATIC=1 too, and
# ANDROID_ARM64=1 on Android if their compiler does not define __aarch64__.
target_compile_definitions(granny2_static PRIVATE BUILDING_GRANNY_STATIC=1)

if(MSVC)
    # /MD by default (CMAKE_MSVC_RUNTIME_LIBRARY overrides it). Unreal Engine,
    # for example, always uses the release DLL CRT.
    if(NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
        set_property(TARGET granny2_static PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    endif()
    target_compile_definitions(granny2_static PRIVATE
        _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE WIN32_LEAN_AND_MEAN)
    # C and C++ only: the assembler (ml64) does not know these options and
    # reads some of them its own way (/Zc:... becomes /Zs, "syntax check only",
    # and no object file is written).
    target_compile_options(granny2_static PRIVATE
        $<$<COMPILE_LANGUAGE:C,CXX>:/W1>                  # third-party code: serious warnings only
        $<$<COMPILE_LANGUAGE:C,CXX>:/GS->                 # as the original RAD libraries
        $<$<COMPILE_LANGUAGE:C,CXX>:/Z7>                  # debug info inside the .lib (no separate .pdb)
        $<$<COMPILE_LANGUAGE:CXX>:/GR->                   # no RTTI
        $<$<COMPILE_LANGUAGE:CXX>:/wd5033>                # 'register' is no longer a storage class
        $<$<COMPILE_LANGUAGE:CXX>:/Zc:strictStrings->)    # string literal to LPVOID (unpatched winxx_granny_windows.cpp)
else()
    target_compile_options(granny2_static PRIVATE
        -fno-strict-aliasing   # 2012 code with type punning
        -fno-exceptions
        -fno-rtti
        -ffunction-sections
        -fdata-sections
        -w)                    # third-party code
endif()
