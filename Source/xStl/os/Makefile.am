INCLUDES = -I $(top_srcdir)/Include

if DEBUG
DBGFLAGS = -ggdb -DDEBUG
else
DBGFLAGS = -g
endif

lib_LTLIBRARIES = libxstl_os.la

libxstl_os_la_SOURCES = filename.cpp files.cpp lockable.cpp osrand.cpp threadedClass.cpp fragmentsDescriptor.cpp lock.cpp  \
                        processorFeatures.cpp x86ProcessorFeatures.cpp \
                        os.cpp streamMemoryAccesser.cpp thread.cpp threadUnsafeMemoryAccesser.cpp virtualMemoryAccesser.cpp \
                        dynamicLibrary.cpp
libxstl_os_la_CFLAGS = $(CFLAGS_XSTL_COMMON) $(DBGFLAGS) $(AM_CFLAGS)
libxstl_os_la_CPPFLAGS = $(CFLAGS_XSTL_COMMON) $(DBGFLAGS) $(AM_CFLAGS)

if UNICODE
libxstl_os_la_CFLAGS+= -DXSTL_UNICODE -D_UNICODE
libxstl_os_la_CPPFLAGS+= -DXSTL_UNICODE -D_UNICODE
endif


if TLS
libxstl_os_la_SOURCES += certStore.cpp
libxstl_os_la_LIBADD = -lcrypto
if TLS_MAC
libxstl_os_la_SOURCES += UnixOS/macCertStore.cpp
libxstl_os_la_LDFLAGS = -framework Security -framework CoreFoundation
endif
endif
libxstl_os_la_SOURCES += sandboxProcess.cpp
