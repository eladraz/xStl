cmake_minimum_required (VERSION 2.6...3.5)
project (xstl_tests)
set (xstl_tests_VERSION_MAJOR 1)
set (xstl_tests_VERSION_MINOR 0)

if(MSVC)
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} /W3")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /W3")
else()
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -fPIC  -Wno-write-strings")
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -fPIC  -Wno-write-strings")
endif()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/out/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/out/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/out/bin)

# Multi-config generators (Visual Studio, Xcode) pick the configuration at build
# time and append its name to the output directories; keep the flat layout.
foreach(_config ${CMAKE_CONFIGURATION_TYPES})
	string(TOUPPER ${_config} _config)
	set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${_config} ${CMAKE_ARCHIVE_OUTPUT_DIRECTORY})
	set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${_config} ${CMAKE_LIBRARY_OUTPUT_DIRECTORY})
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${_config} ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
endforeach()

if(CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -DDEBUG")
	set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -DDEBUG")
else()
	if(NOT CMAKE_BUILD_TYPE)
		message(WARNING "cmake was execute without specify build type, run cmake -DCMAKE_BUILD_TYPE=Release for release build")
		set(CMAKE_BUILD_TYPE Debug)
	endif()

	if(CMAKE_BUILD_TYPE MATCHES Debug)
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ggdb -DDEBUG")
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -ggdb -DDEBUG")
	endif()

	if(CMAKE_BUILD_TYPE MATCHES RelWithDebInfo)
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g")
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -g")
	endif()
endif()

add_executable(xstl_tests
     test_compression.cpp
     test_md5.cpp
     test_operators.cpp
     test_string.cpp
     test_nstring.cpp
     test_uniquePtr.cpp
     test_exception.cpp
     test_treeMap.cpp
     test_utf16.cpp
     test_counter.cpp
     test_osRandom.cpp
     test_stringStream.cpp
     sampleProtocol.cpp
     test_endian.cpp
     test_filename.cpp
     test_setArray.cpp
     test_threadClasses.cpp
     test_event.cpp
     test_pmac.cpp
     test_prf.cpp
     test_sha1.cpp
     test_alignment.cpp
     test_hash.cpp
     test_random.cpp
     test_smartptr.cpp
     test_array.cpp
     test_algorithm.cpp
     test_hmac_md5.cpp
     test_rle.cpp
     test_mersenneTwister.cpp
     test_socket.cpp
     test_callback.cpp
     test_hmac_sha1.cpp
     tests.cpp
     test_stream.cpp
     test_stdio.cpp
     test_osServices.cpp
     test_processServices.cpp
     test_posixPath.cpp
     test_posixProcess.cpp
     test_posixFile.cpp
     test_posixSocket.cpp
     test_socketUnix.cpp
     test_poller.cpp
     test_futex.cpp
     test_atomic.cpp
     test_thread.cpp
     test_threadLocal.cpp
     test_dynamicLibrary.cpp
     test_processSignals.cpp
     test_virtualMemory.cpp
     test_processorFeatures.cpp
     test_faultCatcher.cpp
     test_codeRegion.cpp
     test_fileExt.cpp)

set(ENV{XSTL_PATH} ../)

include_directories($ENV{XSTL_PATH}/Include)
include_directories($ENV{ELF_PATH}/Include)
include_directories($ENV{DISMOUNT_PATH}/Include)

find_package (Threads)
target_link_libraries(xstl_tests ${CMAKE_THREAD_LIBS_INIT})

# Try to find CMake single library
	find_library(LIBXSTLCM NAMES xStlcm xStlcm_static HINTS $ENV{XSTL_PATH}/out/lib)
	target_link_libraries(xstl_tests ${LIBXSTLCM})
if(NOT LIBXSTLCM)
	find_library(LIBXSTL xstl HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_DATA xstl_data HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_EXCEPT xstl_except HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_OS xstl_os HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_PARSER xstl_parser HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_STREAM xstl_stream HINTS $ENV{XSTL_PATH}/out/lib)
	find_library(LIBXSTL_UNIX xstl_unix HINTS $ENV{XSTL_PATH}/out/lib)

	target_link_libraries(xstl_tests ${LIBXSTL} ${LIBXSTL_DATA} ${LIBXSTL_EXCEPT}
	                              ${LIBXSTL_OS} ${LIBXSTL_PARSER} ${LIBXSTL_STREAM}
	                              ${LIBXSTL_UNIX})
endif()
if (WIN32)
	# Sockets and WaitOnAddress (cFutex), as in xStlTests.vcxproj (after xStl, for GNU ld)
	target_link_libraries(xstl_tests ws2_32 synchronization)
endif()

# The fault catcher register probes are assembly on Windows x64 and ARM64 (Win32
# has none): ml64 for x64, armasm64 for ARM64, as in xStlTests.vcxproj for x64
if(MSVC)
	if(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "ARM64")
		enable_language(ASM_MARMASM)
		target_sources(xstl_tests PRIVATE faultCatcherArm64.asm)
	elseif(CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
		enable_language(ASM_MASM)
		target_sources(xstl_tests PRIVATE faultCatcherX64.asm)
	endif()
endif()


if (UNIX)
	add_definitions(-DLINUX)
endif()
if (WIN32)
	add_definitions(-DWIN32)
	# XSTL_UNICODE (below) makes character wide; the Win32 API must match (as in xStl.vcxproj)
	add_definitions(-DUNICODE)
endif()

add_definitions(-DXSTL_UNICODE)
add_definitions(-D_UNICODE)

target_compile_features(xstl_tests PRIVATE cxx_auto_type)
target_compile_features(xstl_tests PRIVATE cxx_range_for)

# The raw Linux futex calls are tested on Linux only
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	target_sources(xstl_tests PRIVATE test_linuxFutex.cpp)
endif()

# POSIX signal tests: Linux and macOS only
if(UNIX)
	target_sources(xstl_tests PRIVATE test_posixSignals.cpp)
endif()

# Shared object opened by test_dynamicLibrary.cpp (the Unix tests use it; the
# Windows tests use kernel32.dll). It lands next to the test binary, and the
# test gets its path at build time.
if(UNIX)
	add_library(xstl_dynamicLibrary_fixture SHARED dynamicLibrary_fixture.c)
	set_target_properties(xstl_dynamicLibrary_fixture PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY ${CMAKE_RUNTIME_OUTPUT_DIRECTORY})
	add_dependencies(xstl_tests xstl_dynamicLibrary_fixture)
	target_compile_definitions(xstl_tests PRIVATE
		"XSTL_DYNAMICLIB_FIXTURE_PATH=\"$<TARGET_FILE:xstl_dynamicLibrary_fixture>\"")
	target_link_libraries(xstl_tests ${CMAKE_DL_LIBS})
endif()
