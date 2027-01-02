cmake_minimum_required (VERSION 2.6...3.5)
project (xStl)
set (xStl_VERSION_MAJOR 1)
set (xStl_VERSION_MINOR 0)

option(XSTL_CLIPBOARD "Build the desktop clipboard implementation" ON)

# xStl requires C++11 at minimum (move semantics), unless the user chose a standard
if(NOT CMAKE_CXX_STANDARD)
	set(CMAKE_CXX_STANDARD 11)
endif()

if(XSTL_CLIPBOARD AND APPLE)
	if(CMAKE_VERSION VERSION_LESS 3.16)
		message(FATAL_ERROR "The macOS clipboard requires CMake 3.16 or later")
	endif()
	enable_language(OBJCXX)
	set(CMAKE_OBJCXX_STANDARD ${CMAKE_CXX_STANDARD})
endif()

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

list(APPEND XSTL_LIB_FILES
	Source/xStl/types.cpp
	Source/xStl/remoteAddress.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/data/Alignment.cpp
	Source/xStl/data/char.cpp
	Source/xStl/data/codepage.cpp
	Source/xStl/data/utf16.cpp
	Source/xStl/data/counter.cpp
	Source/xStl/data/datastream.cpp
	Source/xStl/data/endian.cpp
	Source/xStl/data/hash.cpp
	Source/xStl/data/nstring.cpp
	Source/xStl/data/queueFifo.cpp
	Source/xStl/data/serializedObject.cpp
	Source/xStl/data/setArray.cpp
	Source/xStl/data/smartptr.cpp
	Source/xStl/data/string.cpp
	Source/xStl/data/wildcardMatcher.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/enc/digest.cpp
	Source/xStl/enc/encryption.cpp
	Source/xStl/enc/random.cpp
	Source/xStl/enc/utils.cpp
	Source/xStl/enc/digest/Crc16.cpp
	Source/xStl/enc/digest/Crc64.cpp
	Source/xStl/enc/digest/HashDigest.cpp
	Source/xStl/enc/digest/hmac.cpp
	Source/xStl/enc/digest/md5.cpp
	Source/xStl/enc/digest/sha1.cpp
	Source/xStl/enc/enc/rc4.cpp
	Source/xStl/enc/random/pmacRnd.cpp
	Source/xStl/enc/random/prf.cpp
	Source/xStl/enc/random/rc4rnd.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/except/assert.cpp
	Source/xStl/except/exception.cpp
	Source/xStl/except/trace.cpp
	Source/xStl/except/traceStack.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/os/filename.cpp
	Source/xStl/os/files.cpp
	Source/xStl/os/dynamicLibrary.cpp
	Source/xStl/os/lockable.cpp
	Source/xStl/os/osrand.cpp
	Source/xStl/os/processorFeatures.cpp
	Source/xStl/os/x86ProcessorFeatures.cpp
	Source/xStl/os/threadedClass.cpp
	Source/xStl/os/fragmentsDescriptor.cpp
	Source/xStl/os/lock.cpp
	Source/xStl/os/os.cpp
	Source/xStl/os/sandboxProcess.cpp
	Source/xStl/os/streamMemoryAccesser.cpp
	Source/xStl/os/thread.cpp
	Source/xStl/os/threadUnsafeMemoryAccesser.cpp
	Source/xStl/os/virtualMemoryAccesser.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/parser/braces.cpp
	Source/xStl/parser/except.cpp
	Source/xStl/parser/parser.cpp
	Source/xStl/parser/types.cpp
	Source/xStl/parser/variable.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/stream/basicIO.cpp
	Source/xStl/stream/cacheStream.cpp
	Source/xStl/stream/filterStream.cpp
	Source/xStl/stream/marginStringerStream.cpp
	Source/xStl/stream/memoryStream.cpp
	Source/xStl/stream/huffman.cpp
	Source/xStl/stream/inflate.cpp
	Source/xStl/stream/rle.cpp
	Source/xStl/stream/socketAddr.cpp
	Source/xStl/stream/socketStream.cpp
	Source/xStl/stream/traceStream.cpp
	Source/xStl/stream/bitStream.cpp
	Source/xStl/stream/fileStream.cpp
	Source/xStl/stream/lzw.cpp
	Source/xStl/stream/ioStream.cpp
	Source/xStl/stream/memoryAccesserStream.cpp
	Source/xStl/stream/socketException.cpp
	Source/xStl/stream/stringerStream.cpp
	Source/xStl/stream/endianFilterStream.cpp
)

list(APPEND XSTL_LIB_FILES
	Source/xStl/utils/dumpMemory.cpp
	Source/xStl/utils/TimeoutMonitor.cpp
)

if (UNIX)
	set(CMAKE_MACOSX_RPATH 1)
	add_definitions(-DLINUX)
	list(APPEND XSTL_LIB_FILES
		Source/xStl/os/UnixOS/unixFile.cpp
		Source/xStl/os/UnixOS/unixFilename.cpp
		Source/xStl/os/UnixOS/unixOSRand.cpp
		Source/xStl/os/UnixOS/unixThread.cpp
		Source/xStl/os/UnixOS/unixFutex.cpp
		Source/xStl/os/UnixOS/linuxFutex.cpp
		Source/xStl/os/UnixOS/unixOS.cpp
		Source/xStl/os/UnixOS/unixMutex.cpp
		Source/xStl/os/UnixOS/unixEvent.cpp
		Source/xStl/os/UnixOS/unixVirtualMemory.cpp
		Source/xStl/os/UnixOS/unixProcessorFeatures.cpp
		Source/xStl/os/UnixOS/unixPosixPath.cpp
		Source/xStl/os/UnixOS/unixPosixProcess.cpp
		Source/xStl/os/UnixOS/unixChildProcess.cpp
		Source/xStl/os/UnixOS/unixSandboxProcess.cpp
		Source/xStl/os/UnixOS/unixPosixFile.cpp
		Source/xStl/os/UnixOS/unixPosixSocket.cpp
		Source/xStl/os/UnixOS/unixPoller.cpp
		Source/xStl/os/UnixOS/unixDynamicLibrary.cpp
		Source/xStl/os/UnixOS/unixProcessSignals.cpp
		Source/xStl/os/UnixOS/unixPosixSignals.cpp
		Source/xStl/os/UnixOS/unixFaultCatcher.cpp
		Source/xStl/os/UnixOS/unixThreadLocalPointer.cpp
	)
	if(XSTL_CLIPBOARD)
		if(APPLE)
			list(APPEND XSTL_LIB_FILES Source/xStl/os/UnixOS/macClipboard.mm)
			set_source_files_properties(Source/xStl/os/UnixOS/macClipboard.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
		else()
			list(APPEND XSTL_LIB_FILES Source/xStl/os/UnixOS/unixClipboard.cpp)
		endif()
	endif()
endif()
if (WIN32)
	add_definitions(-DWIN32)
	# XSTL_UNICODE (below) makes character wide; the Win32 API must match (as in xStl.vcxproj)
	add_definitions(-DUNICODE)
	list(APPEND XSTL_LIB_FILES
		Source/xStl/os/WindowsOS/event.cpp
		Source/xStl/os/WindowsOS/winFutex.cpp
		Source/xStl/os/WindowsOS/mutex.cpp
		Source/xStl/os/WindowsOS/osExcept.cpp
		Source/xStl/os/WindowsOS/winFile.cpp
		Source/xStl/os/WindowsOS/winFilename.cpp
		Source/xStl/os/WindowsOS/winRandom.cpp
		Source/xStl/os/WindowsOS/winThread.cpp
		Source/xStl/os/WindowsOS/winVirtualMemory.cpp
		Source/xStl/os/WindowsOS/winProcessorFeatures.cpp
		Source/xStl/os/WindowsOS/winPosixPath.cpp
		Source/xStl/os/WindowsOS/winPosixProcess.cpp
		Source/xStl/os/WindowsOS/winChildProcess.cpp
		Source/xStl/os/WindowsOS/winPoller.cpp
		Source/xStl/os/WindowsOS/winDynamicLibrary.cpp
		Source/xStl/os/WindowsOS/winProcessSignals.cpp
		Source/xStl/os/WindowsOS/winFaultCatcher.cpp
		Source/xStl/os/WindowsOS/winThreadLocalPointer.cpp
		Source/xStl/os/WindowsOS/winPosixFile.cpp
		Source/xStl/os/WindowsOS/winPosixSocket.cpp
		Source/xStl/os/WindowsOS/windowsOS.cpp
		Source/xStl/stream/pipeStream.cpp
	)
	if(XSTL_CLIPBOARD)
		list(APPEND XSTL_LIB_FILES Source/xStl/os/WindowsOS/winClipboard.cpp)
	endif()
endif()

include_directories(Include)
add_library(xStlcm_static STATIC ${XSTL_LIB_FILES})
if(NOT MSVC)
	# xStl has no dllexport annotations, so an MSVC DLL would export nothing
	add_library(xStlcm SHARED ${XSTL_LIB_FILES})
endif()

# dlopen (cDynamicLibrary) is in libc on glibc 2.34+ and in libdl before it
if(UNIX)
	target_link_libraries(xStlcm_static ${CMAKE_DL_LIBS})
	target_link_libraries(xStlcm ${CMAKE_DL_LIBS})
endif()

foreach(lib xStlcm_static xStlcm)
    if(TARGET ${lib})
        if(APPLE)
            target_link_libraries(${lib} "-framework Security" "-framework CoreFoundation")
            if(XSTL_CLIPBOARD)
                target_link_libraries(${lib} "-framework AppKit")
            endif()
        elseif(WIN32)
            target_link_libraries(${lib} userenv advapi32)
            if(XSTL_CLIPBOARD)
                target_link_libraries(${lib} user32)
            endif()
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            target_link_libraries(${lib} rt)
        endif()
    endif()
endforeach()

add_definitions(-DXSTL_UNICODE)
add_definitions(-D_UNICODE)

option(XSTL_ICU "Build ICU-backed multibyte text codecs" OFF)
if(XSTL_ICU)
	find_package(ICU COMPONENTS uc REQUIRED)
	enable_testing()
	# The source list is shared by the static and shared targets above. Add the
	# optional implementation to both without changing default xStl builds.
	foreach(lib xStlcm_static xStlcm)
		if(TARGET ${lib})
			target_sources(${lib} PRIVATE Source/xStl/data/textCodec.cpp)
			target_link_libraries(${lib} ICU::uc)
			target_compile_definitions(${lib} PUBLIC XSTL_ICU=1)
		endif()
	endforeach()
	add_executable(xStlCodecTests tests/test_textCodec.cpp)
	target_link_libraries(xStlCodecTests xStlcm_static)
	add_test(NAME xStlCodecTests COMMAND xStlCodecTests)
endif()

option(XSTL_TLS "Build the OpenSSL certificate store, TLS and HTTP/1.1 client" OFF)
if(XSTL_TLS)
    find_package(OpenSSL 3 REQUIRED)
    set(TLS_SOURCES Source/xStl/stream/networkOperation.cpp
                    Source/xStl/stream/tlsStream.cpp
                    Source/xStl/stream/httpClient.cpp
                    Source/xStl/os/certStore.cpp)
    set(TLS_LIBS OpenSSL::SSL OpenSSL::Crypto)
    if(APPLE)
        list(APPEND TLS_SOURCES Source/xStl/os/UnixOS/macCertStore.cpp)
        list(APPEND TLS_LIBS "-framework Security" "-framework CoreFoundation")
    elseif(WIN32)
        list(APPEND TLS_SOURCES Source/xStl/os/WindowsOS/winCertStore.cpp)
        list(APPEND TLS_LIBS crypt32 ws2_32)
    endif()
    foreach(lib xStlcm_static xStlcm)
        if(TARGET ${lib})
            target_sources(${lib} PRIVATE ${TLS_SOURCES})
            target_link_libraries(${lib} ${TLS_LIBS})
            target_compile_definitions(${lib} PUBLIC XSTL_TLS=1)
        endif()
    endforeach()
endif()

option(XSTL_CLIPBOARD_TESTS "Test the process-local Unix clipboard" OFF)
if(XSTL_CLIPBOARD AND XSTL_CLIPBOARD_TESTS AND UNIX AND NOT APPLE)
    enable_testing()
    add_executable(clipboardTests tests/test_clipboard.cpp)
    target_link_libraries(clipboardTests xStlcm_static)
    add_test(NAME clipboard COMMAND clipboardTests)
endif()

option(XSTL_COMPRESSION_TESTS "Build the stream compression tests" OFF)
if(XSTL_COMPRESSION_TESTS)
    enable_testing()
    add_executable(compressionTests tests/test_inflate.cpp)
    target_link_libraries(compressionTests xStlcm_static ${CMAKE_DL_LIBS})
    add_test(NAME compression COMMAND compressionTests)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME compressionInterop COMMAND ${Python3_EXECUTABLE}
                 ${CMAKE_CURRENT_SOURCE_DIR}/tests/inflateFixture.py $<TARGET_FILE:compressionTests>)
    endif()
endif()

option(XSTL_TLS_TESTS "Build isolated HTTP and TLS integration tests" OFF)
if(XSTL_TLS AND XSTL_TLS_TESTS)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_executable(xStlHttpTests tests/test_httpClient.cpp)
    target_link_libraries(xStlHttpTests xStlcm_static)
    add_test(NAME xStlHttpTests COMMAND ${Python3_EXECUTABLE}
             ${CMAKE_CURRENT_SOURCE_DIR}/tests/httpFixture.py $<TARGET_FILE:xStlHttpTests>)
endif()

option(XSTL_CHILD_PROCESS_TESTS "Build child process IPC tests" OFF)
if(XSTL_CHILD_PROCESS_TESTS)
    enable_testing()
    add_executable(childProcessWorker tests/childProcessWorker.cpp)
    target_link_libraries(childProcessWorker xStlcm_static ${CMAKE_DL_LIBS})
    add_executable(childProcessTests tests/test_childProcess.cpp)
    target_link_libraries(childProcessTests xStlcm_static ${CMAKE_DL_LIBS})
    add_dependencies(childProcessTests childProcessWorker)
    if(WIN32)
        target_link_libraries(childProcessTests ws2_32 synchronization)
        target_link_libraries(childProcessWorker ws2_32 synchronization)
    endif()
    add_test(NAME childProcess COMMAND childProcessTests)
    set_tests_properties(childProcess PROPERTIES TIMEOUT 15)

    include(cmake/xStlSandbox.cmake)
    add_executable(sandboxWorker tests/sandboxWorker.cpp)
    add_executable(sandboxTests tests/test_sandboxProcess.cpp)
    target_link_libraries(sandboxWorker xStlcm_static)
    target_link_libraries(sandboxTests xStlcm_static)
    add_dependencies(sandboxTests sandboxWorker childProcessWorker)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/xstl-sandbox-fixture.txt" "private host data")
    foreach(target sandboxWorker sandboxTests)
        target_compile_definitions(${target} PRIVATE XSTL_FIXTURE="${CMAKE_CURRENT_BINARY_DIR}/xstl-sandbox-fixture.txt")
    endforeach()
    xstl_configure_sandbox_worker(sandboxWorker org.xstl.tests.sandboxWorker)
    if(APPLE)
        add_executable(unsignedSandboxWorker tests/sandboxWorker.cpp)
        target_link_libraries(unsignedSandboxWorker xStlcm_static)
        target_compile_definitions(unsignedSandboxWorker PRIVATE XSTL_FIXTURE="${CMAKE_CURRENT_BINARY_DIR}/xstl-sandbox-fixture.txt")
        add_dependencies(sandboxTests unsignedSandboxWorker)
    elseif(WIN32)
        target_link_libraries(sandboxWorker ws2_32 synchronization)
        target_link_libraries(sandboxTests ws2_32 synchronization)
    endif()
    add_test(NAME sandboxProcess COMMAND sandboxTests)
    set_tests_properties(sandboxProcess PROPERTIES TIMEOUT 30)
endif()
