INCLUDES = -I $(top_srcdir)/Include

if DEBUG
DBGFLAGS = -ggdb -DDEBUG
else
DBGFLAGS = -g
endif

lib_LTLIBRARIES = libxstl_unix.la

libxstl_unix_la_SOURCES = unixFile.cpp  unixFilename.cpp  unixMutex.cpp  unixOS.cpp  unixThread.cpp  unixFutex.cpp  unixThreadLocalPointer.cpp  linuxFutex.cpp  unixOSRand.cpp  unixEvent.cpp  unixVirtualMemory.cpp  unixPosixPath.cpp  unixPosixFile.cpp  unixPosixSocket.cpp
libxstl_unix_la_LDFLAGS =
libxstl_unix_la_CFLAGS = $(CFLAGS_XSTL_COMMON) $(DBGFLAGS) $(AM_CFLAGS)
libxstl_unix_la_CPPFLAGS = $(CFLAGS_XSTL_COMMON) $(DBGFLAGS) $(AM_CFLAGS)

if UNICODE
libxstl_unix_la_CFLAGS+= -DXSTL_UNICODE -D_UNICODE
libxstl_unix_la_CPPFLAGS+= -DXSTL_UNICODE -D_UNICODE
endif
libxstl_unix_la_SOURCES += unixPosixProcess.cpp unixChildProcess.cpp
libxstl_unix_la_SOURCES += unixPoller.cpp
libxstl_unix_la_SOURCES += unixProcessorFeatures.cpp
libxstl_unix_la_SOURCES += unixDynamicLibrary.cpp
libxstl_unix_la_SOURCES += unixProcessSignals.cpp
libxstl_unix_la_SOURCES += unixPosixSignals.cpp
libxstl_unix_la_SOURCES += unixFaultCatcher.cpp
libxstl_unix_la_SOURCES += unixSandboxProcess.cpp
if CLIPBOARD_MAC
libxstl_unix_la_SOURCES += macClipboard.mm
libxstl_unix_la_OBJCXXFLAGS = -fobjc-arc
libxstl_unix_la_LDFLAGS += -framework AppKit
else
libxstl_unix_la_SOURCES += unixClipboard.cpp
endif
if TLS_MAC
# Sandbox signing is checked even when the optional TLS client is disabled.
libxstl_unix_la_LDFLAGS += -framework Security -framework CoreFoundation
endif
