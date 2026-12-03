cmake_minimum_required(VERSION 3.20)

# Runtime do C++ embutido na DLL (/MT): não depende do Visual C++ Redistributable no Windows nem no Proton.
cmake_policy(SET CMP0091 NEW)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(kof_combos VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Parte portátil: notação e arquivo de combos.
add_library(kofc_core STATIC src/notation.cpp src/combofile.cpp src/inputs.cpp src/tracker.cpp src/library.cpp src/hotkeys.cpp src/characters.cpp src/inifile.cpp src/padshortcuts.cpp src/stats.cpp src/gamescan.cpp src/recorder.cpp)
target_include_directories(kofc_core PUBLIC src)
if(MSVC)
	target_compile_options(kofc_core PUBLIC /utf-8 /W4)
else()
	target_compile_options(kofc_core PUBLIC -Wall -Wextra)
endif()

enable_testing()
add_executable(kofc_tests tests/test_main.cpp)
target_link_libraries(kofc_tests PRIVATE kofc_core)
target_compile_definitions(kofc_tests PRIVATE KOFC_CASES_FILE="${CMAKE_SOURCE_DIR}/tests/notation_cases.tsv"
	KOFC_GUIDE_FILE="${CMAKE_SOURCE_DIR}/combos/kof-guia.txt")
if(MSVC)
	target_compile_definitions(kofc_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME kofc_tests COMMAND kofc_tests)

# Addon do ReShade (só para Windows; roda no Linux pelo Proton).
if(WIN32)
	set(RESHADE_DIR "${CMAKE_SOURCE_DIR}/third_party/reshade" CACHE PATH "Pasta do ReShade (cabeçalhos em include/)")
	set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui" CACHE PATH "Pasta do Dear ImGui na versão usada pelo ReShade")

	# O arquivo de combos de exemplo vai embutido: o addon cria kof-combos.txt na primeira vez.
	set(template_src "${CMAKE_SOURCE_DIR}/combos/kof-combos.txt")
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${template_src}")
	file(READ "${template_src}" KOFC_TEMPLATE)
	configure_file(cmake/template_combos.inc.in "${CMAKE_BINARY_DIR}/generated/template_combos.inc" @ONLY)

	# Versão na DLL (o ReShade mostra "KOF Combos vX.Y.Z")
	enable_language(RC)
	configure_file(cmake/version.rc.in "${CMAKE_BINARY_DIR}/generated/version.rc" @ONLY)

	add_library(kof_combos SHARED src/addon.cpp src/gamestate.cpp "${CMAKE_BINARY_DIR}/generated/version.rc")
	target_include_directories(kof_combos SYSTEM PRIVATE "${RESHADE_DIR}/include" "${IMGUI_DIR}")
	target_include_directories(kof_combos PRIVATE "${CMAKE_BINARY_DIR}/generated")
	target_compile_definitions(kof_combos PRIVATE _CRT_SECURE_NO_WARNINGS)
	target_link_libraries(kof_combos PRIVATE kofc_core shell32)
	# O ReShade carrega addons de 64 bits com a extensão .addon64.
	set_target_properties(kof_combos PROPERTIES PREFIX "" SUFFIX ".addon64")
endif()
