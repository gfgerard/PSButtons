# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 gfgerard and the PSButtons contributors
# Additional permissions under GNU GPL version 3 section 7: see COPYING.md

cmake_minimum_required(VERSION 3.24)
project(PSButtons VERSION 0.4.0 LANGUAGES C CXX ASM_MASM)  # the one place the version lives
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")  # static CRT: one less DLL to ship

# MinHook (BSD-2), vendored in third_party/: inline hooks for protected exes whose import table is a stub.
set(MINHOOK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/minhook-1.3.4")
add_library(minhook STATIC "${MINHOOK_DIR}/src/buffer.c" "${MINHOOK_DIR}/src/hook.c" "${MINHOOK_DIR}/src/trampoline.c"
            "${MINHOOK_DIR}/src/hde/hde64.c")
target_include_directories(minhook PUBLIC "${MINHOOK_DIR}/include")

configure_file(version.rc.in "${CMAKE_CURRENT_BINARY_DIR}/version.rc" @ONLY)
add_library(PSButtons SHARED dllmain.cpp proxy.cpp proxy_thunks.asm swap.cpp icons.cpp glyphs.cpp ue.cpp ue3.cpp hooks.cpp log.cpp proxy.def
            "${CMAKE_CURRENT_BINARY_DIR}/version.rc")
set_target_properties(PSButtons PROPERTIES OUTPUT_NAME dsound)
target_compile_definitions(PSButtons PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE "PSB_VERSION=\"${PROJECT_VERSION}\"")
target_compile_options(PSButtons PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /utf-8 /Zi>)
target_include_directories(PSButtons PRIVATE "${MINHOOK_DIR}/src")  # hde64 decoder (in minhook.lib)
target_link_libraries(PSButtons PRIVATE minhook psapi)
target_link_options(PSButtons PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:%_PDB%)  # a running game must not lock the build's .pdb

# Offline test of the glyph classifier (no game needed): build/PSButtons/Release/glyphs_test.exe
add_executable(glyphs_test glyphs_test.cpp glyphs.cpp)
target_compile_options(glyphs_test PRIVATE /W4 /permissive- /utf-8)
