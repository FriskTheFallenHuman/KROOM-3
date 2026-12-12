cmake_minimum_required(VERSION 2.6...3.22 FATAL_ERROR)

set_property(GLOBAL PROPERTY PREDEFINED_TARGETS_FOLDER  "")
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

set(CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/CMakeModules")

project(Kroom3BFG
		VERSION "1.3.0"
		DESCRIPTION "Fork of RBDOOM3-BFG v1.3.0 source port aims to modernize DOOM 3 BFG"
		HOMEPAGE_URL "https://github.com/FriskTheFallenHuman/KROOM-3"
		LANGUAGES C CXX)

option(FORCE_COLOR_OUTPUT "Always produce ANSI-colored output (GNU/Clang only)." OFF)
option(COMPILE_COMMANDS "Generate compile_commands.json" OFF)
option(TOOLS "Compile the built-in wxWidgets based tools" ON)
option(USE_PRECOMPILED_HEADERS "Use precompiled headers during build" ON)
option(FFMPEG "Use FMPEG to render other video formats" OFF)
option(BUILD_RENDERER_OPENGL "Build the OpenGL renderer module" ON)
option(ONATIVE "Optimize for the host CPU" OFF)
option(REPRODUCIBLE_BUILD "Replace __DATE__ and __TIME__ by hardcoded values for reproducible builds." OFF)
option(WINRT "Build for Windows RT" OFF)
option(WINDOWS10 "Build for Windows 10" ON)
option(USE_SYSTEM_LIBS "Prefer system-installed libraries over FetchContent" OFF)
option(BUILD_GAME_DLL "Do not build the engine with the game code embbeded onto the exe" ON)
option(USE_STEAMWORKS "Build the engine with steam integration" OFF)
option(UTILS "Build the miscellaneous tools (idFont/dmap/aas/ect)" ON)
set(STEAM_APP_ID "208200" CACHE STRING "Steam App ID passed to the engine (208200 = Doom 3 BFG Edition)")
set(SIMD_LEVEL "sse2" CACHE STRING "x86 instruction set level the whole engine is compiled for: sse2, sse3, sse4.1, avx or avx2.")
set_property(CACHE SIMD_LEVEL PROPERTY STRINGS sse2 sse3 sse4.1 avx avx2)

# Some FetchContent dependencies do not explicitly sets SHARED or STATIC, so we force them to be static to avoid linking issues with shared libraries.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Force static libraries" FORCE)

include(CPUDefine)

if(UNIX)
	# SRS - Disable precompiled headers when cross-compiling on OSX, e.g. when creating universal binaries
	#     - Also disable precompiled headers when using the Ninja Multi-Config generator on linux or macOS
	if((CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "x86_64" AND CMAKE_OSX_ARCHITECTURES MATCHES "arm64" ) OR
	   (CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "arm64"  AND CMAKE_OSX_ARCHITECTURES MATCHES "x86_64") OR
	   (CMAKE_GENERATOR MATCHES "Ninja Multi-Config"))
		set(USE_PRECOMPILED_HEADERS OFF)
	endif()

	# SRS - For single-config dev builds, define NO_MULTI_CONFIG to search for basepath up 1 dir level vs 2
	if((CMAKE_GENERATOR MATCHES "Unix Makefiles") OR
	   (CMAKE_GENERATOR MATCHES "Ninja" AND NOT CMAKE_GENERATOR MATCHES "Multi-Config"))
		add_definitions(-DNO_MULTI_CONFIG)
	endif()
endif()

if(REPRODUCIBLE_BUILD)
	# don't use __DATE__ and __TIME__ macros so builds are reproducible
	add_definitions(-DID_REPRODUCIBLE_BUILD)
endif()

if(COMPILE_COMMANDS)
	set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

if (FORCE_COLOR_OUTPUT)
	if (CMAKE_COMPILER_IS_GNUCC)
		add_compile_options(-fdiagnostics-color=always)
	elseif(CMAKE_C_COMPILER_ID MATCHES "Clang")
		add_compile_options(-fcolor-diagnostics)
	endif()
endif()

macro(SET_FORCED_OPTION option value)
	set(${option} ${value} CACHE INTERNAL "" FORCE)
endmacro()

include(FetchContent)
macro(find_or_fetch PACKAGE_NAME)
	if(USE_SYSTEM_LIBS)
		find_package(${PACKAGE_NAME} REQUIRED)
		include_directories(${${PACKAGE_NAME}_INCLUDE_DIRS})
	else()
		find_package(${PACKAGE_NAME} QUIET)
		if(NOT ${PACKAGE_NAME}_FOUND)
			message(STATUS "Fetching ${PACKAGE_NAME}")
			FetchContent_Declare(
				${PACKAGE_NAME}
				${ARGN}
			)
			FetchContent_MakeAvailable(${PACKAGE_NAME})
			FetchContent_GetProperties(${PACKAGE_NAME})

			include_directories(${${PACKAGE_NAME}_SOURCE_DIR} ${${PACKAGE_NAME}_SOURCE_DIR}/include ${${PACKAGE_NAME}_BINARY_DIR}/include)
		endif()
	endif()
endmacro()

configure_file("${CMAKE_SOURCE_DIR}/config.h.in" "${CMAKE_BINARY_DIR}/config.h")

set(cpu_arch)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
	set(cpu_arch "x86_64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
	set(cpu_arch "x86")
endif()
if(NOT MSVC)
	set(cpu_arch "${cpu}")
endif()

if(NOT MSVC)
	message(STATUS "Building ${CMAKE_BUILD_TYPE} for ${os}-${cpu}")
else()
	message(STATUS "Building ${CMAKE_BUILD_TYPE} for ${os}-${cpu_arch} with Visual Studio ${CMAKE_VS_VERSION}")
endif()

if(CMAKE_COMPILER_IS_GNUCC OR (CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC"))

	add_compile_options(-pipe)
	#add_compile_options(-Wall)
	add_compile_options(-Wno-error=format-security)
	add_compile_options(-Wno-error=format)
	add_compile_options(-Wno-format-zero-length)
	add_compile_options(-Wno-nonnull)

	# Compiler check (needs -std=c++17 flag)
	include(CheckCXXCompilerFlag)
	CHECK_CXX_COMPILER_FLAG("-std=c++17" COMPILER_SUPPORTS_CXX17)
	if(COMPILER_SUPPORTS_CXX17)
		set(CMAKE_CXX_STANDARD 17)
		set(CMAKE_CXX_STANDARD_REQUIRED ON)
		set(CMAKE_CXX_EXTENSIONS OFF)
	else()
		message(FATAL_ERROR "The compiler ${CMAKE_CXX_COMPILER} has no C++17 support. Please use a different C++ compiler.")
	endif()

	if(NOT WIN32)
		CHECK_CXX_COMPILER_FLAG("-fvisibility=hidden" CXX_HAS_FVISIBILITY)
		if(NOT CXX_HAS_FVISIBILITY)
			message(FATAL_ERROR "Compiler does not support -fvisibility")
		endif()
		add_compile_options(-fvisibility=hidden)
	endif()

	if (CPU_OPTIMIZATION)
		SEPARATE_ARGUMENTS(CPU_OPTIMIZATION)
		add_compile_options(${CPU_OPTIMIZATION})
	endif()

	if(WIN32)
		# require msvcr70.dll or newer for _aligned_malloc etc
		# I think it is from Visual C++ .NET 2002, so it should be available on any remotely modern system.
		add_definitions(-D__MSVCRT_VERSION__=0x0700)

		if(MINGW)
			include_directories(extern/mingw-hacks)
		endif()
	endif()

	add_compile_options(-Wno-pragmas -Wno-unused-variable -Wno-switch -Wno-unused-value -Winvalid-pch -Wno-multichar)
	if(CMAKE_C_COMPILER_ID MATCHES "Clang")
		# add clang-specific settings for warnings (the second one make sure clang doesn't complain
		# about unknown -W flags, like -Wno-unused-but-set-variable)
		# SRS - Add -Wno-expansion-to-defined, Wno-nullability-completeness and -Wno-shorten-64-to-32 to list of warning settings
		add_compile_options(-Wno-local-type-template-args -Wno-unknown-warning-option -Wno-inline-new-delete -Wno-switch-enum -Wno-expansion-to-defined -Wno-nullability-completeness -Wno-shorten-64-to-32 -Wno-nontrivial-memcall)
	endif()

	if(NOT CMAKE_CROSSCOMPILING AND ONATIVE)
		if(CMAKE_SYSTEM_PROCESSOR MATCHES "((powerpc|ppc)64le)|(mips64)")
			add_compile_options(-mcpu=native)
		else()
			add_compile_options(-march=native)
		endif()
	endif()

	add_compile_options(-fno-strict-aliasing)

	# SRS - Make sure OSX can find system headers and add support for minimum OSX runtime version
	if(${CMAKE_SYSTEM_NAME} MATCHES "Darwin")
		# SRS - Also add -fasm-blocks otherwise Xcode complains and -Qunused-arguments to silence MMX/SSE unused arg warnings when compiling for Apple arm64
		add_compile_options(-fasm-blocks -Qunused-arguments)
		if(CMAKE_OSX_SYSROOT)
			add_compile_options(-isysroot ${CMAKE_OSX_SYSROOT})
			message(STATUS "Using macOS sysroot: " ${CMAKE_OSX_SYSROOT})
		endif()
		if(CMAKE_OSX_DEPLOYMENT_TARGET)
			add_compile_options(-mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET})
		endif()
	endif()

	set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -ggdb -D_DEBUG -O0")
	#set(CMAKE_C_FLAGS_DEBUGALL "${CMAKE_C_FLAGS_DEBUGALL} -g -ggdb -D_DEBUG")
	#set(CMAKE_C_FLAGS_PROFILE "${CMAKE_C_FLAGS_PROFILE} -g -ggdb -D_DEBUG -O1 -fno-omit-frame-pointer")
	set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -O3 -ffp-contract=off -fomit-frame-pointer -fno-math-errno -fno-trapping-math")
	set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} -g -O3 -ffp-contract=off -fomit-frame-pointer -fno-math-errno -fno-trapping-math")
	set(CMAKE_C_FLAGS_MINSIZEREL "${CMAKE_C_FLAGS_MINSIZEREL} -Os -ffp-contract=off -fomit-frame-pointer -fno-math-errno -fno-trapping-math")

	set(CMAKE_CXX_FLAGS_DEBUG ${CMAKE_C_FLAGS_DEBUG})
	#set(CMAKE_CXX_FLAGS_DEBUGALL ${CMAKE_C_FLAGS_DEBUGALL})
	#set(CMAKE_CXX_FLAGS_PROFILE ${CMAKE_C_FLAGS_PROFILE})
	set(CMAKE_CXX_FLAGS_RELEASE ${CMAKE_C_FLAGS_RELEASE})
	set(CMAKE_CXX_FLAGS_RELWITHDEBINFO ${CMAKE_C_FLAGS_RELWITHDEBINFO})
	set(CMAKE_CXX_FLAGS_MINSIZEREL ${CMAKE_C_FLAGS_MINSIZEREL})

	if(NOT WIN32)
		set(sys_libs pthread ${CMAKE_DL_LIBS})

		if(NOT "${CMAKE_SYSTEM}" MATCHES "Darwin")
			list(APPEND sys_libs rt)
		endif()
	endif()

elseif(MSVC)

	set(CMAKE_CXX_STANDARD 17)
	set(CMAKE_CXX_STANDARD_REQUIRED True)

	# Suppress clang-cl warnings
	if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
		add_compile_options(-Wno-inline-new-delete)
		add_compile_options(-Wno-nontrivial-memcall)
		add_compile_options(-Wno-unused-variable)
		add_compile_options(-Wno-overloaded-virtual)
		add_compile_options(-Wno-local-type-template-args)
		add_compile_options(-Wno-unknown-warning-option)
		add_compile_options(-Wno-switch-enum)
		add_compile_options(-Wno-switch)
		add_compile_options(-Wno-unused-but-set-variable)
		add_compile_options(-Wno-expansion-to-defined)
		add_compile_options(-Wno-nullability-completeness)
		add_compile_options(-Wno-shorten-64-to-32)
		add_compile_options(-Wno-writable-strings)
		add_compile_options(-Wno-tautological-overlap-compare)
		add_compile_options(-Wno-inconsistent-missing-override)
		add_compile_options(-Wno-missing-braces)
		add_compile_options(-Wno-reorder-ctor)
		add_compile_options(-Wno-deprecated-non-prototype)
		add_compile_options(-Wno-unused-private-field) # TODO remove for cleanup
		add_compile_options(-Wno-unused-function)
		add_compile_options(-Wno-microsoft-exception-spec)
		add_compile_options(-Wno-pessimizing-move)
		add_compile_options(-Wno-undefined-bool-conversion)
		add_compile_options(-Wno-unused-local-typedef)
		add_compile_options(-fms-extensions)
		add_compile_options(-Wno-microsoft-include)
		string(REPLACE "/MP" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
		string(REPLACE "/MP" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
		string(REPLACE "/MP" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
		string(REPLACE "/MP" "" CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE}")
		string(REPLACE "/MP" "" CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
		string(REPLACE "/MP" "" CMAKE_C_FLAGS_MINSIZEREL "${CMAKE_C_FLAGS_MINSIZEREL}")
		string(REPLACE "/MP" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
		string(REPLACE "/MP" "" CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE}")
		string(REPLACE "/MP" "" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
		string(REPLACE "/MP" "" CMAKE_CXX_FLAGS_MINSIZEREL "${CMAKE_CXX_FLAGS_MINSIZEREL}")
	else()
		set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} /D _DEBUG /MP /MDd")
		set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} /MP /Oi /Oy /MD")
		set(CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO} /MP /Oi /MDd")
		set(CMAKE_C_FLAGS_MINSIZEREL "${CMAKE_C_FLAGS_MINSIZEREL} /MP /Oi /Oy /MD")

		set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /MP /MDd")
		set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /MP /Oi /Oy /MD")
		set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /MP /MDd")
		set(CMAKE_CXX_FLAGS_MINSIZEREL "${CMAKE_CXX_FLAGS_MINSIZEREL} /MP /Oi /Oy /MD")
	endif()

	# RB: without /SAFESEH:NO we can't link against ffmpeg libs and VS2013 or we have to build our own
	# libs for newer compilers
	set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG} /SAFESEH:NO")
	set(CMAKE_EXE_LINKER_FLAGS_MINSIZEREL "${CMAKE_EXE_LINKER_FLAGS_MINSIZEREL} /SAFESEH:NO")
	set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /SAFESEH:NO")
	set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} /SAFESEH:NO")

	add_definitions(-DWIN32
					-D_WINDOWS
					-D_CRT_SECURE_NO_DEPRECATE
					-D_CRT_NONSTDC_NO_DEPRECATE
					-D_CRT_SECURE_NO_WARNINGS
					-D_MBCS)

	if( WINRT OR WINDOWS10 ) # Windows RT
		add_definitions(-DUSE_WINRT)
	endif()

	if(NOT CMAKE_CL_64)
		add_definitions(-D_USE_32BIT_TIME_T)
	endif()

	set(sys_libs dbghelp iphlpapi winmm wsock32 shlwapi ${CMAKE_DL_LIBS})

	if(MSVC)
		if(WINDOWS10)
			list(APPEND sys_libs dxguid)
		else()
			find_package(WindowsSDK REQUIRED)
			get_windowssdk_library_dirs("${WINDOWSSDK_LATEST_DIR}" WINSDK_LIB_DIRS)

			set(WINSDK_LIB_DIR "")
			foreach(_dir ${WINSDK_LIB_DIRS})
				if(EXISTS "${_dir}/dinput8.lib")
					set(WINSDK_LIB_DIR "${_dir}")
					break()
				endif()
			endforeach()

			list(APPEND sys_libs "${WINSDK_LIB_DIR}/dxguid.lib")
		endif()
	endif()
endif()

if(TOOLS)
	add_definitions(-DID_ALLOW_TOOLS)
endif()

add_definitions(-DID_PC)

if (USE_INTRINSICS_SSE)
	add_definitions(-DUSE_INTRINSICS_SSE)

	string(TOLOWER "${SIMD_LEVEL}" simd_level)
	set(simd_flags)
	if(simd_level STREQUAL "sse2")
		set(id_simd_base_level 0)
	elseif(simd_level STREQUAL "sse3")
		set(id_simd_base_level 1)
		set(simd_flags -msse3)
	elseif(simd_level STREQUAL "sse4.1" OR simd_level STREQUAL "sse41")
		set(id_simd_base_level 2)
		set(simd_flags -msse4.1)
	elseif(simd_level STREQUAL "avx")
		set(id_simd_base_level 3)
		set(simd_flags -mavx)
		set(simd_flags_msvc /arch:AVX)
	elseif(simd_level STREQUAL "avx2")
		set(id_simd_base_level 4)
		set(simd_flags -mavx2 -mfma)
		set(simd_flags_msvc /arch:AVX2)
	else()
		message(FATAL_ERROR "SIMD_LEVEL must be one of sse2, sse3, sse4.1 (or sse41), avx, avx2 (got '${SIMD_LEVEL}')")
	endif()

	if(ONATIVE AND NOT CMAKE_CROSSCOMPILING)
		# -march=native means the compiler will pick the best one.
		message(STATUS "SIMD level: whatever -march=native enables (ONATIVE)")
	else()
		add_definitions(-DID_SIMD_BASE_LEVEL=${id_simd_base_level})
		if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
			# MSVC has no switch for SSE3 / SSE4.1
			add_compile_options(${simd_flags_msvc})
		else()
			add_compile_options(${simd_flags})
		endif()
		# MaskedOcclusionCulling picks its SSE4.1 / AVX2 / AVX-512 paths at runtime.
		foreach(simd_flag ${simd_compile_flags})
			add_compile_options("$<$<NOT:$<STREQUAL:$<TARGET_PROPERTY:NAME>,MaskedOcclusionCulling>>:${simd_flag}>")
		endforeach()
		message(STATUS "SIMD level: ${simd_level} (the SIMD processors are picked at runtime up to AVX2)")
	endif()
endif()

include_directories(extern/glad/include)

##################### Dependencies ###########################

set(sys_thirdparty)
set(sys_thirdparty_dependencies)

if(UNIX)
	find_package(PkgConfig REQUIRED)
endif()

if(FFMPEG)
	add_definitions(-DUSE_FFMPEG)
	if(WIN32)
		include_directories(extern/ffmpeg/include)
		if(CMAKE_CL_64)
			link_directories(extern/ffmpeg/lib/x86_64)
		else()
			link_directories(extern/ffmpeg/lib/Win32)
		endif()
		set(FFmpeg_LIBRARIES avcodec avformat avutil swscale swresample)
	else()
		find_package(FFMPEG REQUIRED)
		include_directories(${FFMPEG_INCLUDE_DIRS})
	endif()
	list(APPEND sys_thirdparty ${FFmpeg_LIBRARIES})
endif()

if(UNIX)
	find_package(OpenAL REQUIRED)
	include_directories(${OPENAL_INCLUDE_DIR})
else()
	SET_FORCED_OPTION(ALSOFT_NO_CONFIG_UTIL OFF)
	SET_FORCED_OPTION(ALSOFT_UTILS OFF)
	SET_FORCED_OPTION(ALSOFT_EXAMPLES OFF)
	SET_FORCED_OPTION(ALSOFT_TESTS OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL_UTILS OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL_EXAMPLES OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL_AMBDEC_PRESETS OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL_HRTF_DATA OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL_CONFIG OFF)
	SET_FORCED_OPTION(ALSOFT_INSTALL OFF)
	SET_FORCED_OPTION(ALSOFT_UPDATE_BUILD_VERSION OFF)
	SET_FORCED_OPTION(ALSOFT_ENABLE_MODULES OFF)

	# OpenAL
	find_or_fetch(OpenAL
		GIT_REPOSITORY https://github.com/kcat/openal-soft.git
		GIT_TAG master #1.25.2 # This is broken on vs2026
		GIT_SHALLOW TRUE)

	set(OPENAL_LIBRARY OpenAL::OpenAL)
endif()
list(APPEND sys_thirdparty ${OPENAL_LIBRARY})

if(UNIX)
	pkg_check_modules(SDL2 REQUIRED sdl2)
	include_directories(${SDL2_INCLUDE_DIRS})
	link_directories(${SDL2_LIBRARY_DIRS})

	set(SDLX_LIBRARY ${SDL2_LIBRARIES})
else()
	SET_FORCED_OPTION(SDL_STATIC OFF)
	SET_FORCED_OPTION(SDL_SHARED ON)
	SET_FORCED_OPTION(SDL_TEST OFF)
	if(MSVC)
		SET_FORCED_OPTION(SDL_JOYSTICK_XINPUT ON)
	endif()

	# SDL2
	find_or_fetch(SDL2
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-2.30.10
		GIT_SHALLOW TRUE)

	set(SDLX_LIBRARY SDL2::SDL2 SDL2::SDL2main)
endif()
list(APPEND sys_thirdparty ${SDLX_LIBRARY})

if(USE_INTRINSICS_SSE)
	SET_FORCED_OPTION(BUILD_DLL OFF)
	SET_FORCED_OPTION(ENABLE_INSTALL OFF)
	if(NOT MSVC)
		SET_FORCED_OPTION(USE_AVX512 ON)
	endif()

	# MaskedOcclusionCulling
	find_or_fetch(MaskedOcclusionCulling
		GIT_REPOSITORY https://github.com/FriskTheFallenHuman/MaskedOcclusionCulling.git
		GIT_TAG v1.0.1)
	if(NOT MSVC AND TARGET MaskedOcclusionCulling)
		target_compile_options(MaskedOcclusionCulling PRIVATE -mxsave)
		if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
			target_compile_options(MaskedOcclusionCulling PRIVATE "SHELL:-include cpuid.h"
				"-D__cpuidex(r,l,s)=__cpuid_count(l,s,(r)[0],(r)[1],(r)[2],(r)[3])")
		endif()
	endif()
	list(APPEND sys_thirdparty_dependencies MaskedOcclusionCulling)
	list(APPEND sys_thirdparty MaskedOcclusionCulling)
endif()

# Reproc
SET_FORCED_OPTION(REPROC_DEVELOP ON)
# REPROC_DEVELOP turns on ASan/UBSan for reproc on *nix, and that leaks into the link line of the whole engine
SET_FORCED_OPTION(REPROC_SANITIZERS OFF)
SET_FORCED_OPTION(REPROC_TEST OFF)
SET_FORCED_OPTION(REPROC_EXAMPLES OFF)
SET_FORCED_OPTION(REPROC_TIDY OFF)
SET_FORCED_OPTION(REPROC_OBJECT_LIBRARIES OFF)
SET_FORCED_OPTION(REPROC_INSTALL OFF)
SET_FORCED_OPTION(REPROC_INSTALL_PKGCONFIG OFF)

find_or_fetch(reproc
	GIT_REPOSITORY https://github.com/daandemeyer/reproc.git
	GIT_TAG v14.2.7
	GIT_SHALLOW TRUE)

include_directories(${reproc_SOURCE_DIR}/reproc++/include)

list(APPEND sys_thirdparty_dependencies reproc++)
list(APPEND sys_thirdparty reproc++)

# CppTrace
SET_FORCED_OPTION(CPPTRACE_BUILD_TESTING OFF)
SET_FORCED_OPTION(CPPTRACE_BUILD_BENCHMARKING OFF)
SET_FORCED_OPTION(CPPTRACE_BUILD_TOOLS OFF)
SET_FORCED_OPTION(CPPTRACE_BUILD_SHARED OFF)

find_or_fetch(cpptrace
	GIT_REPOSITORY https://github.com/jeremy-rifkin/cpptrace.git
	GIT_TAG v1.0.4
	GIT_SHALLOW TRUE)

# libBinkDec
SET_FORCED_OPTION(CREATE_INSTALL OFF)
if(WIN32)
	SET_FORCED_OPTION(BUILD_SHARED ON)
	SET_FORCED_OPTION(BUILD_STATIC OFF)
	set(BINKDEC_TARGET BINKDEC::BINKDEC)
else()
	SET_FORCED_OPTION(BUILD_SHARED OFF)
	SET_FORCED_OPTION(BUILD_STATIC ON)
	set(BINKDEC_TARGET BINKDEC::BINKDECSTATIC)
endif()

find_or_fetch(libbinkdec
	GIT_REPOSITORY https://github.com/FriskTheFallenHuman/libbinkdec.git
	GIT_TAG v1.0.0-hotfix
	GIT_SHALLOW TRUE)

if(TARGET binkdec_static)
	set_target_properties(binkdec_static PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

list(APPEND sys_thirdparty_dependencies ${BINKDEC_TARGET})
list(APPEND sys_thirdparty ${BINKDEC_TARGET})

# wxWidgets
if(UNIX)
	find_package(wxWidgets REQUIRED COMPONENTS core base adv aui propgrid stc html xml)
	include(${wxWidgets_USE_FILE})
	set(WXWIDGETS_LIBRARY ${wxWidgets_LIBRARIES})
else()
	SET_FORCED_OPTION(wxBUILD_SAMPLES OFF)
	SET_FORCED_OPTION(wxBUILD_TESTS OFF)
	SET_FORCED_OPTION(wxBUILD_DEMOS OFF)
	SET_FORCED_OPTION(wxBUILD_INSTALL OFF)
	SET_FORCED_OPTION(wxBUILD_MONOLITHIC ON)
	SET_FORCED_OPTION(wxBUILD_SHARED ON)

	find_or_fetch(wxWidgets
		GIT_REPOSITORY https://github.com/wxWidgets/wxWidgets.git
		GIT_TAG v3.3.3
		GIT_SHALLOW TRUE
	)
	
	set(WXWIDGETS_LIBRARY wxWidgets::wxWidgets)
endif()
list(APPEND sys_thirdparty ${WXWIDGETS_LIBRARY})

# SteamWorksSDK
if(USE_STEAMWORKS)
	add_subdirectory(extern/PipeDownloader/cmake)

	find_path(STEAM_INCLUDE_DIR "steam_api.h" PATH_SUFFIXES "stean")

	file(GLOB_RECURSE _sw_header "${CMAKE_SOURCE_DIR}/extern/PipeDownloader/steam/include/steam_api.h")
	if(NOT _sw_header)
		message(FATAL_ERROR "steam_api.h not found under ${CMAKE_SOURCE_DIR}/extern/PipeDownloader/steam/include")
	endif()
	list(GET _sw_header 0 _sw_header)
	get_filename_component(_sw_include "${_sw_header}" DIRECTORY)
	get_filename_component(_sw_include "${_sw_include}" DIRECTORY)

	include_directories(${_sw_include})
	
	if(WIN32)
		if(CMAKE_SIZEOF_VOID_P EQUAL 8)
			set(_sw_libname "steam_api64.lib")
		else()
			set(_sw_libname "steam_api.lib")
		endif()
	elseif(APPLE)
		set(_sw_libname "libsteam_api.dylib")
	else()
		set(_sw_libname "libsteam_api.so")
	endif()
	file(GLOB_RECURSE _sw_lib "${CMAKE_SOURCE_DIR}/extern/PipeDownloader/steam/lib/steam/${_sw_libname}")
	if(NOT _sw_lib)
		message(FATAL_ERROR "${_sw_libname} not found under ${CMAKE_SOURCE_DIR}/extern/PipeDownloader/steam/lib/steam")
	endif()
	list(GET _sw_lib 0 _sw_lib)

	file(GLOB_RECURSE _sw_ticketlib "${CMAKE_CURRENT_SOURCE_DIR}/extern/PipeDownloader/steam/lib/steam/sdkencryptedappticket*.lib")

	link_directories(${_sw_lib})

	if(_sw_ticketlib)
		list(GET _sw_ticketlib 0 _sw_ticketlib)
		link_directories(${_sw_ticketlib})
	endif()

	add_definitions(-DUSE_STEAMWORKS -DSTEAM_APP_ID=${STEAM_APP_ID})

	list(APPEND sys_thirdparty_dependencies PipeDownloader)
	list(APPEND sys_thirdparty ${_sw_lib})
endif()

# SDL_Image (SDL2 Branch)
if(UNIX)
	pkg_check_modules(SDL2_IMAGE REQUIRED SDL2_image)
	include_directories(${SDL2_IMAGE_INCLUDE_DIRS})
	link_directories(${SDL2_IMAGE_LIBRARY_DIRS})

	set(SDLX_IMAGE_LIBRARY ${SDL2_IMAGE_LIBRARIES})
else()
	SET_FORCED_OPTION(SDL2_DISABLE_INSTALL ON)
	SET_FORCED_OPTION(SDL2IMAGE_SAMPLES OFF)
	SET_FORCED_OPTION(SDL2IMAGE_TESTS OFF)
	SET_FORCED_OPTION(SDL2IMAGE_AVIF OFF)
	SET_FORCED_OPTION(SDL2IMAGE_BMP OFF)
	SET_FORCED_OPTION(SDL2IMAGE_GIF OFF)
	SET_FORCED_OPTION(SDL2IMAGE_JPG ON)
	SET_FORCED_OPTION(SDL2IMAGE_JXL OFF)
	SET_FORCED_OPTION(SDL2IMAGE_LBM OFF)
	SET_FORCED_OPTION(SDL2IMAGE_PCX OFF)
	SET_FORCED_OPTION(SDL2IMAGE_PNG ON)
	SET_FORCED_OPTION(SDL2IMAGE_PNM OFF)
	SET_FORCED_OPTION(SDL2IMAGE_QOI OFF)
	SET_FORCED_OPTION(SDL2IMAGE_SVG OFF)
	SET_FORCED_OPTION(SDL2IMAGE_TGA OFF)
	SET_FORCED_OPTION(SDL2IMAGE_TIF OFF)
	SET_FORCED_OPTION(SDL2IMAGE_WEBP OFF)
	SET_FORCED_OPTION(SDL2IMAGE_XCF OFF)
	SET_FORCED_OPTION(SDL2IMAGE_XPM OFF)
	SET_FORCED_OPTION(SDL2IMAGE_XV OFF)
	
	set(BUILD_SHARED_LIBS ON)
	find_or_fetch(SDL2_image
		GIT_REPOSITORY https://github.com/libsdl-org/SDL_image.git
		GIT_TAG release-2.8.12
		GIT_SHALLOW TRUE)
	unset(BUILD_SHARED_LIBS)

	set(SDLX_IMAGE_LIBRARY SDL2_image::SDL2_image)
endif()
list(APPEND sys_thirdparty ${SDLX_IMAGE_LIBRARY})

##################### Core ###########################

file(GLOB src_cm cm/*.cpp cm/*.h)
source_group("CM" FILES ${src_cm})

file(GLOB src_framework framework/*.cpp framework/*.h)
list(REMOVE_ITEM src_framework ${CMAKE_CURRENT_SOURCE_DIR}/framework/Session.cpp)
source_group("Framework" FILES ${src_framework})

# These files are funny
set_source_files_properties(
	${CMAKE_CURRENT_SOURCE_DIR}/framework/precompiled.cpp
	PROPERTIES
	SKIP_PRECOMPILE_HEADERS ON)

file(GLOB src_renderer_base renderer/*.cpp renderer/*.c renderer/*.h)
list(REMOVE_ITEM src_renderer_base ${CMAKE_CURRENT_SOURCE_DIR}/renderer/BoundsTrack.cpp ${CMAKE_CURRENT_SOURCE_DIR}/renderer/BoundsTrack.h)
source_group("Renderer" FILES ${src_renderer_base})

file(GLOB src_renderer_color renderer/Color/*.cpp renderer/Color/*.h)
source_group("Renderer\\Color" FILES ${src_renderer_color})

file(GLOB src_renderer_dxt renderer/DXT/*.cpp renderer/DXT/*.h)
source_group("Renderer\\DXT" FILES ${src_renderer_dxt})

file(GLOB src_renderer_smaa renderer/SMAA/*.h)
source_group("Renderer\\SMAA" FILES ${src_renderer_smaa})

# These files are funny
set_source_files_properties(
	${CMAKE_CURRENT_SOURCE_DIR}/renderer/DXT/DXTDecoder.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/renderer/DXT/DXTEncoder.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/renderer/DXT/DXTEncoder_SSE2.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/renderer/RenderLog.cpp
	PROPERTIES
	SKIP_PRECOMPILE_HEADERS ON)

#always_optimize_sourcefile(renderer/stblib_impls.c)

file(GLOB src_sound sound/*.cpp sound/*.c sound/*.h)
source_group("Sound" FILES ${src_sound})

# Don't use precompiled headers for sound/stbvorbis_impl.c source.
set_source_files_properties(
	sound/stbvorbis_impl.c
	PROPERTIES
	SKIP_PRECOMPILE_HEADERS ON
	LANGUAGE C)

#always_optimize_sourcefile(sound/stbvorbis_impl.c)

file(GLOB src_sys sys/*.cpp sys/*.h)
source_group("Sys" FILES ${src_sys})

file(GLOB src_sys_common sys/common/*.cpp sys/common/*.h)
source_group("Sys\\Common" FILES ${src_sys_common})

if(USE_STEAMWORKS)
	file(GLOB src_sys_steam sys/steam/*.cpp sys/steam/*.h)
	source_group("Sys\\Steam" FILES ${src_sys_steam})
endif()

file(GLOB src_sys_sdl sys/sdl/*.cpp sys/sdl/*.h)
source_group("Sys\\SDL" FILES ${src_sys_sdl})

file(GLOB src_ui ui/*.cpp ui/*.h)
list(REMOVE_ITEM src_ui ${CMAKE_CURRENT_SOURCE_DIR}/ui/GameWindow.cpp)
source_group("UI" FILES ${src_ui})

list(REMOVE_ITEM src_sys_sdl
	${CMAKE_CURRENT_SOURCE_DIR}/sys/sdl/DeviceManagerLocal.cpp
	${CMAKE_CURRENT_SOURCE_DIR}/sys/sdl/DeviceManagerLocal.h)

set(src_core
	${src_cm}
	${src_framework}
	${src_sound}
	${src_sys}
	${src_sys_sdl}
	${src_sys_common}
	${src_ui})

if(USE_STEAMWORKS)
	list(APPEND src_core ${src_sys_steam})
endif()

##################### Compilers ###########################

file(GLOB src_tools tools/*.cpp tools/*.h)
source_group("Tools" FILES ${src_tools})

file(GLOB src_tools_compilers CONFIGURE_DEPENDS tools/compilers/*.cpp tools/compilers/*.h)
source_group("Tools\\Compilers" FILES ${src_tools_compilers})

file(GLOB src_dmap tools/compilers/dmap/*.cpp tools/compilers/dmap/*.h)
source_group("Tools\\Compilers\\Dmap" FILES ${src_dmap})

file(GLOB src_aas tools/compilers/aas/*.cpp tools/compilers/aas/*.h)
source_group("Tools\\Compilers\\AAS" FILES ${src_aas})

file(GLOB src_roq tools/compilers/roqvq/*.cpp tools/compilers/roqvq/*.h)
source_group("Tools\\Compilers\\RoqVq" FILES ${src_roq})

file(GLOB src_amplitude tools/compilers/amplitude/*.cpp tools/compilers/amplitude/*.h)
source_group("Tools\\Compilers\\Amplitude" FILES ${src_amplitude})

file(GLOB src_debugger_server tools/debugger/server/*.cpp tools/debugger/server/*.h)
source_group("Tools\\Debugger\\Server" FILES ${src_debugger_server})

set(src_compilers
	${src_tools}
	${src_tools_compilers}
	${src_dmap}
	${src_aas}
	${src_roq}
	${src_amplitude}
	${src_debugger_server})

list(APPEND src_core ${src_compilers})

##################### Tools Common ###########################

file(GLOB src_common tools/common/*.cpp tools/common/*.h)
if(NOT TOOLS)
	list(FILTER src_common EXCLUDE REGEX ".*/(ConsoleWidget|ImageUtils|SyntaxKeywords)\\.(cpp|h)$")
endif()
source_group("Tools\\Common" FILES ${src_common})

##################### Tools ImGUI ###########################

file(GLOB src_imgui_editor tools/imgui/*.cpp tools/imgui/*.h)
source_group("Tools\\ImGUI" FILES ${src_imgui_editor})

file(GLOB src_imgui_utils tools/imgui/util/*.cpp tools/imgui/util/*.h)
source_group("Tools\\ImGUI\\Utils" FILES ${src_imgui_utils})

file(GLOB src_imgui_lighteditor tools/imgui/lighteditor/*.cpp tools/imgui/lighteditor/*.h)
source_group("Tools\\ImGUI\\LightEditor" FILES ${src_imgui_lighteditor})

file(GLOB src_imgui_soundeditor tools/imgui/soundeditor/*.cpp tools/imgui/soundeditor/*.h)
source_group("Tools\\ImGUI\\SoundEditor" FILES ${src_imgui_soundeditor})

file(GLOB src_imgui_afeditor tools/imgui/afeditor/*.cpp tools/imgui/afeditor/*.h)
source_group("Tools\\ImGUI\\AFEditor" FILES ${src_imgui_afeditor})

file(GLOB src_imgui_particleeditor tools/imgui/particleeditor/*.cpp tools/imgui/particleeditor/*.h)
source_group("Tools\\ImGUI\\ParticleEditor" FILES ${src_imgui_particleeditor})

file(GLOB src_imgui_decleditor tools/imgui/decleditor/*.cpp tools/imgui/decleditor/*.h)
source_group("Tools\\ImGUI\\DeclEditor" FILES ${src_imgui_decleditor})

file(GLOB src_imgui_scripteditor tools/imgui/scripteditor/*.cpp tools/imgui/scripteditor/*.h)
source_group("Tools\\ImGUI\\ScriptEditor" FILES ${src_imgui_scripteditor})

set(src_tools_imgui
	${src_imgui_editor}
	${src_imgui_utils}
	${src_imgui_lighteditor}
	${src_imgui_soundeditor}
	${src_imgui_afeditor}
	${src_imgui_decleditor}
	${src_imgui_scripteditor}
	${src_imgui_particleeditor})

list(APPEND src_core ${src_tools_imgui})

##################### Tools wxWidgets ###########################

file(GLOB src_tools_base tools/*.h)
source_group("Tools" FILES ${src_tools_base})

file(GLOB src_comafx tools/comafx/*.cpp tools/comafx/*.h)
source_group("Tools\\ComAfxs" FILES ${src_comafx})

file(GLOB src_proptree tools/common/PropTree/*.cpp tools/common/PropTree/*.h)
source_group("Tools\\Common\\PropTree" FILES ${src_proptree})

file(GLOB src_debugger_client tools/debugger/client/*.cpp tools/debugger/client/*.h)
source_group("Tools\\Debugger\\Client" FILES ${src_debugger_client})

file(GLOB src_guieditor tools/guied/*.cpp tools/guied/*.h)
source_group("Tools\\GuiEd" FILES ${src_guieditor})

file(GLOB src_materialeditor tools/materialeditor/*.cpp tools/materialeditor/*.h)
source_group("Tools\\MaterialEditor" FILES ${src_materialeditor})

file(GLOB src_radianteditor tools/radiant/*.cpp tools/radiant/*.h)
source_group("Tools\\Radiant" FILES ${src_radianteditor})

set(src_tools
	${src_tools_base}
	${src_comafx}
	${src_common}
	${src_proptree}
	${src_debugger_client}
	${src_decleditor}
	${src_guieditor}
	${src_materialeditor}
	${src_radianteditor})

if(TOOLS)
	list(APPEND src_core ${src_tools})
else()
	list(APPEND src_core ${src_common})
endif()

include_directories(
	${CMAKE_BINARY_DIR}
	${CMAKE_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/idlib
	${CMAKE_SOURCE_DIR}/extern
	${CMAKE_SOURCE_DIR}/extern/imgui
	${CMAKE_SOURCE_DIR}/extern/cpptrace/include)

add_definitions(-D__DOOM__)
if(${BUILD_GAME_DLL})
	add_definitions(-D__DOOM_DLL__)
endif()

add_subdirectory(idlib)
add_subdirectory(d3xp)
add_subdirectory(extern)
if(UTILS)
	add_subdirectory(tools/compilers/fontconverter)
endif()

if(NOT MSVC AND BUILD_GAME_DLL)
	set_target_properties(idLib external PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

# Group every FetchContent'd target under "third-party" in IDE solutions.
function(_collect_targets out dir)
	get_property(_targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
	get_property(_subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
	foreach(_sub IN LISTS _subdirs)
		_collect_targets(_sub_targets "${_sub}")
		list(APPEND _targets ${_sub_targets})
	endforeach()
	set(${out} "${_targets}" PARENT_SCOPE)
endfunction()

_collect_targets(_all_targets "${CMAKE_SOURCE_DIR}")
foreach(_tgt IN LISTS _all_targets)
	get_target_property(_type ${_tgt} TYPE)
	if(_type STREQUAL "INTERFACE_LIBRARY")
		continue()
	endif()

	get_target_property(_dir ${_tgt} SOURCE_DIR)
	cmake_path(IS_PREFIX FETCHCONTENT_BASE_DIR "${_dir}" NORMALIZE _is_dep)
	if(_is_dep)
		#get_target_property(_folder ${_tgt} FOLDER)
		#if(_folder)
		#	set_target_properties(${_tgt} PROPERTIES FOLDER "third-party/${_folder}")
		#else()
		set_target_properties(${_tgt} PROPERTIES FOLDER "third-party")
		#endif()
	endif()
endforeach()

if(MSVC)
	file(GLOB src_sound_openal sound/OpenAL/*.cpp sound/OpenAL/*.h)
	source_group("Sound\\OpenAL" FILES ${src_sound_openal})
	list(APPEND src_core ${src_sound_openal})

	if(TOOLS)
		list(APPEND src_core ${src_tools})
	endif()

	file(GLOB src_sys_win32 sys/win32/*.cpp sys/win32/*.h)
	source_group("Sys//Win32" FILES ${src_sys_win32})

	file(GLOB_RECURSE src_sys_win32_rc sys/win32/rc/res/*.ico sys/win32/rc/*.manifest sys/win32/rc/*.rc sys/win32/rc/*.h)
	source_group("Sys//Win32//RC" FILES ${src_sys_win32_rc})

	list(APPEND src_core ${src_sys_win32} ${src_sys_win32_rc})
else()
	file(GLOB src_sys_posix sys/posix/*.cpp sys/posix/*.h)
	source_group("Sys//Posix" FILES ${src_sys_posix})

	list(APPEND src_core ${src_sys_posix})

	if(UNIX)
		# SRS - Added support for OpenAL Soft headers on OSX (vs default macOS SDK headers)
		if(${CMAKE_SYSTEM_NAME} MATCHES "Darwin" AND NOT OPENAL_INCLUDE_DIR MATCHES "SDKs/MacOSX.*\.sdk")
			include_directories(${OPENAL_INCLUDE_DIR})
			add_definitions(-DUSE_OPENAL_SOFT_INCLUDES)
		endif()

		file(GLOB src_sound_openal sound/OpenAL/*.cpp sound/OpenAL/*.h)
		source_group("Sound\\OpenAL" FILES ${src_sound_openal})
		list(APPEND src_core ${src_sound_openal})
	endif()

	if(MACOSX_BUNDLE)
		# define contents of macOS app bundle Resources folder
		set(MACOS_RESOURCES sys/posix/res/Doom3BFG.icns ../base)
		source_group("Resources" FILES ${MACOS_RESOURCES})
		set_source_files_properties(${MACOS_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

		# enable Xcode to display the icons file properly
		set_source_files_properties(sys/posix/res/Doom3BFG.icns PROPERTIES XCODE_EXPLICIT_FILE_TYPE .icns)

		# add macOS bundle properties to executable
		set(MACOSX_BUNDLE_BUNDLE_NAME ${CMAKE_PROJECT_NAME})
		set(MACOSX_BUNDLE_BUNDLE_VERSION ${CMAKE_PROJECT_VERSION})
		set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${CMAKE_PROJECT_VERSION})
		set(MACOSX_BUNDLE_ICON_FILE Doom3BFG.icns)
		set(MACOSX_BUNDLE_INFO_STRING "${CMAKE_PROJECT_DESCRIPTION}")
		set(MACOSX_BUNDLE_COPYRIGHT "")						# to be added by author if desired
	endif()
endif()

##################### Renderer modules ###########################

function(add_renderer_module api)
	set(_tgt ref_neo_${api})
	if(api STREQUAL "opengl")
		file(GLOB src_renderer_opengl renderer/OpenGL/*.cpp renderer/OpenGL/*.h)
		source_group("Renderer\\OpenGL" FILES ${src_renderer_opengl})
		set(_api_sources ${src_renderer_opengl})
	endif()
	
	set(src_renderer_shared
		${CMAKE_CURRENT_SOURCE_DIR}/sys/sdl/DeviceManagerLocal.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/sys/sdl/DeviceManagerLocal.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclTable.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclTable.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclSkin.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclSkin.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclParticle.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclParticle.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclAtmos.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DeclAtmos.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DemoFile.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/DemoFile.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/File.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/File.h
		${CMAKE_CURRENT_SOURCE_DIR}/framework/Compressor.cpp
		${CMAKE_CURRENT_SOURCE_DIR}/framework/Compressor.h)

	add_library(${_tgt} SHARED
		${src_renderer_base}
		${src_renderer_color}
		${src_renderer_dxt}
		${src_renderer_smaa}
		${_api_sources}
		${src_renderer_shared})

	target_compile_definitions(${_tgt} PRIVATE RENDERER_DLL)

	file(GLOB_RECURSE src_external_glad "${CMAKE_SOURCE_DIR}/extern/glad/src/*.c" "${CMAKE_SOURCE_DIR}/extern/glad/include/*.h")

	if(api STREQUAL "opengl")
		find_package(OpenGL REQUIRED)
		include_directories(${OPENGL_INCLUDE_DIRS})
		if(UNIX)
			set(src_gl_libs OpenGL::GL)
		else()
			set(src_gl_libs OpenGL::GL OpenGL::GLU)
		endif()

		target_sources(${_tgt} PRIVATE ${CMAKE_SOURCE_DIR}/idlib/geometry/RenderMatrix.cpp)
		set_source_files_properties(${CMAKE_SOURCE_DIR}/idlib/geometry/RenderMatrix.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

		set(glad_c_files ${src_external_glad})
		list(FILTER glad_c_files INCLUDE REGEX "\\.c$")
		set_source_files_properties(${glad_c_files} PROPERTIES LANGUAGE C SKIP_PRECOMPILE_HEADERS ON)
		source_group("Glad" FILES ${src_external_glad})
		target_sources(${_tgt} PRIVATE ${src_external_glad})
		target_include_directories(${_tgt} BEFORE PRIVATE ${OPENGL_INCLUDE_DIRS} "${CMAKE_SOURCE_DIR}/extern/glad/include")
		target_link_libraries(${_tgt} PRIVATE ${src_gl_libs})
	endif()

	set(_renderer_thirdparty ${sys_thirdparty})
	list(REMOVE_ITEM _renderer_thirdparty ${OPENAL_LIBRARY})
	target_link_libraries(${_tgt} PRIVATE idLib external ${sys_libs} ${_renderer_thirdparty})

	if(USE_PRECOMPILED_HEADERS)
		target_precompile_headers(${_tgt} PRIVATE ${CMAKE_SOURCE_DIR}/idlib/precompiled.h)
	endif()

	if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
		target_link_options(${_tgt} PRIVATE -Wl,--no-undefined)
	endif()

	set_target_properties(${_tgt} PROPERTIES PREFIX "" OUTPUT_NAME "${_tgt}${cpu_arch}" FOLDER "dlls")

	if(NOT WIN32)
		set_target_properties(${_tgt} PROPERTIES SUFFIX ".dll")
	endif()

	if(CMAKE_SIZEOF_VOID_P EQUAL 8)
		set(_out ${CMAKE_SOURCE_DIR}/../bin/x86_64)
	else()
		set(_out ${CMAKE_SOURCE_DIR}/../bin/x86)
	endif()
	set_target_properties(${_tgt} PROPERTIES
		RUNTIME_OUTPUT_DIRECTORY $<1:>${_out}
		LIBRARY_OUTPUT_DIRECTORY $<1:>${_out})
	add_dependencies(${CMAKE_PROJECT_NAME} ${_tgt})
endfunction()

add_executable(${CMAKE_PROJECT_NAME} MACOSX_BUNDLE WIN32 ${src_core})
add_dependencies(${CMAKE_PROJECT_NAME} idLib external ${sys_thirdparty_dependencies})

if(BUILD_RENDERER_OPENGL)
	add_renderer_module(opengl)
endif()

if(NOT BUILD_RENDERER_OPENGL)
	message(FATAL_ERROR "Enable at least one of BUILD_RENDERER_OPENGL")
endif()

##################### Engine ###########################

target_link_libraries(${CMAKE_PROJECT_NAME} idLib $<$<NOT:$<BOOL:${BUILD_GAME_DLL}>>:game> external ${sys_libs} ${sys_thirdparty})
if(NOT ${BUILD_GAME_DLL})
	target_link_libraries(${CMAKE_PROJECT_NAME} "$<LINK_LIBRARY:WHOLE_ARCHIVE,game>")
endif()
if(USE_PRECOMPILED_HEADERS)
	target_precompile_headers(${CMAKE_PROJECT_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/idlib/precompiled.h)
endif()

if (CMAKE_SIZEOF_VOID_P EQUAL 8)
	set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:>${CMAKE_SOURCE_DIR}/../bin/x86_64)
else()
	set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY $<1:>${CMAKE_SOURCE_DIR}/../bin/x86)
endif()

set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES FOLDER "exes")

if(MSVC)
	if (CMAKE_SIZEOF_VOID_P EQUAL 8)
		set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES LINK_FLAGS "/MAP:\"${CMAKE_SOURCE_DIR}/../bin/x86_64/${CMAKE_PROJECT_NAME}.map\"")
	else()
		set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES LINK_FLAGS "/MAP:\"${CMAKE_SOURCE_DIR}/../bin/x86/${CMAKE_PROJECT_NAME}.map\"")
	endif()

	# set MSVC default debug directory on executable
	set_property(DIRECTORY PROPERTY VS_STARTUP_PROJECT ${CMAKE_PROJECT_NAME}) # set MSVC startup project
	set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>")
	set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES VS_DEBUGGER_COMMAND_ARGUMENTS "+set r_vidFullscreen 0 +set sdl_viewlog 1 +set developer 1")

	#CMAKE_BINARY_DIR
	if(CMAKE_CL_64)
		install(TARGETS ${CMAKE_PROJECT_NAME} RUNTIME DESTINATION .)
	else()
		install(TARGETS ${CMAKE_PROJECT_NAME} RUNTIME DESTINATION .)
	endif()

	add_custom_command(
	  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD COMMAND
	  ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:SDL2::SDL2>
		$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
	  VERBATIM )

	add_custom_command(
	  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD COMMAND
	  ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:SDL2_image::SDL2_image>
		$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
	  VERBATIM )

	add_custom_command(
	  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD COMMAND
	  ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:OpenAL>
		$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
	  VERBATIM )

	add_custom_command(
	  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD COMMAND
	  ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:BINKDEC::BINKDEC>
		$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
	  VERBATIM )

	add_custom_command(
	  TARGET ${CMAKE_PROJECT_NAME} POST_BUILD COMMAND
	  ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:wx::mono>
		$<TARGET_FILE_DIR:${CMAKE_PROJECT_NAME}>
	  VERBATIM )
endif()
