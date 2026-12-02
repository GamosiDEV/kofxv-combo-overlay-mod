# Compilação cruzada Linux -> Windows x64 com clang-cl + lld-link e o SDK baixado pelo xwin.
# Uso: cmake -B build/windows -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/clang-cl-xwin.cmake
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

if(NOT XWIN_DIR)
	if(DEFINED ENV{XWIN_DIR})
		set(XWIN_DIR "$ENV{XWIN_DIR}")
	else()
		set(XWIN_DIR "$ENV{HOME}/.local/share/xwin-sdk")
	endif()
endif()
set(XWIN_DIR "${XWIN_DIR}" CACHE PATH "Saída do 'xwin splat' (pastas crt/ e sdk/)")
if(NOT EXISTS "${XWIN_DIR}/crt/include")
	message(FATAL_ERROR "SDK do Windows não encontrado em ${XWIN_DIR}. Veja docs/compilar.md.")
endif()

# No Ubuntu as ferramentas do LLVM podem vir só com sufixo de versão (llvm-lib-21) ou em /usr/lib/llvm-N/bin.
file(GLOB _llvm_dirs LIST_DIRECTORIES true "/usr/lib/llvm-*/bin")
list(SORT _llvm_dirs COMPARE NATURAL ORDER DESCENDING)
foreach(_tool clang-cl lld-link llvm-lib llvm-rc llvm-mt)
	string(MAKE_C_IDENTIFIER "${_tool}" _var)
	find_program(KOFC_${_var} NAMES ${_tool} ${_tool}-21 ${_tool}-20 ${_tool}-19 ${_tool}-18 HINTS ${_llvm_dirs} REQUIRED)
endforeach()
set(CMAKE_C_COMPILER "${KOFC_clang_cl}")
set(CMAKE_CXX_COMPILER "${KOFC_clang_cl}")
set(CMAKE_LINKER "${KOFC_lld_link}")
set(CMAKE_AR "${KOFC_llvm_lib}")
set(CMAKE_RC_COMPILER "${KOFC_llvm_rc}")
set(CMAKE_MT "${KOFC_llvm_mt}")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(_inc "/imsvc \"${XWIN_DIR}/crt/include\" /imsvc \"${XWIN_DIR}/sdk/include/ucrt\" /imsvc \"${XWIN_DIR}/sdk/include/um\" /imsvc \"${XWIN_DIR}/sdk/include/shared\"")
set(CMAKE_C_FLAGS_INIT "${_inc}")
set(CMAKE_CXX_FLAGS_INIT "${_inc} /EHsc")

set(_lib "/libpath:\"${XWIN_DIR}/crt/lib/x86_64\" /libpath:\"${XWIN_DIR}/sdk/lib/um/x86_64\" /libpath:\"${XWIN_DIR}/sdk/lib/ucrt/x86_64\"")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_lib}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_lib}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_lib}")

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
