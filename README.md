![maintained](http://img.shields.io/badge/status-maintained-brightgreen.png)
[![CI](https://github.com/eladraz/xStl/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/eladraz/xStl/actions/workflows/ci.yml)
[![coverity status](https://scan.coverity.com/projects/10737/badge.svg)](https://scan.coverity.com/projects/eladraz-xstl)

xStl
====
xStl is a cross-compile, cross-platform C++ library that implements a set of generic templates for easy development.
The library includes an easy abstraction layer for OS-dependent code.

Requirements
============
Windows
-------
Requires [Visual Studio](http://www.visualstudio.com/en-us/products/visual-studio-express-vs.aspx) Express 2010 or newer, or Visual Studio 2010 or newer.

Ubuntu (Debian)
---------------
`sudo apt-get install automake autoconf libtool build-essential git-core`

CentOS/Fedora/Red Hat
--------------------
* Building tools
    `sudo yum install autoconf automake gcc-c++`
    `sudo dnf install autoconf automake gcc-c++`
> ***Some distributions of CentOS have a problem with libstdc++ (to be verified). For some reason the symbol __cxa_get_exception_ptr is not defined.***

ArchLinux
---------
* Building tools
    `sudo pacman -S base-devel automake autoconf git`
    `sudo pacman -S gcc-multilib libtool-multilib binutils-multilib`

macOS
-----
Tested on macOS 26 (Apple Silicon/arm64) with Apple clang 21.
* CMake build (recommended)
    `xcode-select --install` and `brew install cmake`
* Autotools build (optional, not yet verified on macOS)
    `brew install autoconf automake libtool` (`autogen.sh` uses `glibtoolize` on macOS)

Cygwin
------
Install [Cygwin](http://www.cygwin.com/) with the following packages:
* gcc
* g++
* automake
* autoconf
* libtool

Setting Up Environment
======================
Git
---
```
git clone https://github.com/eladraz/xStl
```

How to Build
============
CMake
-----
CMake is a cross-platform build system for many platforms and systems.
You can read more about it [here](https://cmake.org/install/)

The library and the tests are two separate CMake projects. Build the library
first; it is written to `out/lib` (static `libxStlcm_static.a` and shared `libxStlcm.so`/`.dylib`).
The tests project then finds it there.

```
# Build the library (build type defaults to Debug)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# Build and run the tests (binary is written to tests/out/bin)
cmake -S tests -B tests/build -DCMAKE_BUILD_TYPE=Release
cmake --build tests/build -j
cd tests && ./out/bin/xstl_tests
```

The tests print `OK!` and exit with 0 when every module passes. `Trace: CHECK FAILED`
lines in the output are expected: some tests deliberately trigger assertions.

To use Ninja instead of Make, add `-G Ninja` to the configure commands.

### Sandboxed computation workers

Use `cSandboxProcess` with a trusted sibling executable. Start the worker's
`main` function with the setup handshake and exit if it fails.

```cpp
if (!cSandboxProcess::enter()) return 1;
```

After setup, use `cChildProcess::receive` and `cChildProcess::respond` for
bounded messages.

In CMake include `cmake/xStlSandbox.cmake` and call
`xstl_configure_sandbox_worker(worker org.example.worker)` after defining
the executable. macOS uses that identifier for its app container. Set
`XSTL_SANDBOX_SIGN_IDENTITY` for distribution builds.

```cpp
cSandboxPolicy policy(cSandboxPolicy::AGENT);
policy.setCpuLimit(5000);
cSandboxProcess worker;
if (!worker.start("worker", policy)) return false;
return worker.exchange(request, reply, 1000);
```

The profiles all restrict workers to a single process. Broker files, network
access and other privileged operations through a parent that validates every
request. The handshake depends on the trusted worker calling enter before
handling input. It cannot sandbox an arbitrary uncooperative executable.
There is no fallback when setup fails. An exchange timeout stops the worker.

Linux uses seccomp on x86-64 and AArch64, plus Landlock when available.
Windows uses an AppContainer without capabilities and a job object.
macOS requires a signed App Sandbox worker and hardened runtime.
App containers can access their own storage. CPU limits apply over the
worker lifetime. macOS accepts whole seconds only and rejects hard memory
limits. Linux limits address space and Windows limits process commit.
Zero leaves the corresponding resource limit unset.
Enable `XSTL_CHILD_PROCESS_TESTS` for worker integration tests.

### Clipboard text

`cClipboard` in `xStl/os/clipboard.h` copies UTF-8 byte arrays up to 16 MiB.
Omit the trailing NUL. `getText()` returns false and clears its output if
there is no text. Empty text is a successful read with zero bytes.

Windows uses the system clipboard and macOS uses AppKit. On other Unix
systems, including Linux, the clipboard is **local to the process**. It
cannot exchange text with other applications. GWS uses its own X11
selection protocol for desktop copy and paste. CMake builds the service
by default. Set `-DXSTL_CLIPBOARD=OFF` to omit it.

### Optional TLS and HTTP client

The default build excludes the certificate store, TLS streams and HTTP
client. Enable `XSTL_TLS` to build them with OpenSSL 3 development files.
CMake exports `XSTL_TLS=1` to consumers of the library target. When using
the archive directly, define the same macro for the application.
The loopback tests also require Python 3
with SSL support and the OpenSSL 3 command-line tool on PATH.

```sh
cmake -S . -B build-tls -DCMAKE_BUILD_TYPE=Release -DXSTL_TLS=ON -DXSTL_TLS_TESTS=ON
cmake --build build-tls --config Release -j
ctest --test-dir build-tls -C Release --output-on-failure
```

Use `cHttpClient::post(secure, host, port, target, body, response)` for
an `application/x-www-form-urlencoded` form. Supply up to 16 MiB of
already encoded ASCII, such as `q=a+b&item=%2B`. Empty forms are valid.
The client sets the content type and byte length, uses the same deadline
and response limits as GET, and leaves redirects to the caller.

`head()` requests the status and headers only. `postData()` sends up to
16 MiB of any bytes with a media type which the caller names, or none.
`send()` does the same for any method but CONNECT, TRACE and TRACK, such as
PUT, DELETE, PATCH or OPTIONS.
`setHeaders()` adds up to 32 caller fields of 16384 characters together.
Accept and Content-Type replace the client's values. The fields which the
client controls, such as Host, Cookie, Origin and Content-Length, are
refused, as are repeated names and control characters.

A `cAddressFilter` set with `setAddressFilter()` sees each resolved address
just before the client connects to that address. No second lookup happens,
so a changing DNS answer cannot pass the filter. A request with no allowed
address ends with REFUSED.

The TLS tests belong to the library build. They use temporary certificates
and loopback sockets, including repeated connections with RSA and EC keys.
The regular and TLS builds share the same output directory. When linking the
static archive manually, link OpenSSL SSL and Crypto as well.
On macOS add Security and CoreFoundation. On Windows add crypt32 and ws2_32.

Linux requires an installed CA bundle in the OpenSSL default trust paths.
macOS uses SecTrust and Windows uses the SSL chain policy. Native trust
evaluation disables online certificate fetching. There is no additional
online revocation check. Supplying a PEM file to `cCertStore` replaces
system roots for that store only. A certificate failure aborts the handshake.

Read `cTlsStream::certificateVerdict()` or `cHttpResponse::certificateVerdict`
for the trust decision, including NOT_CHECKED before verification. Linux
system roots and explicit PEM stores are cached for five minutes. Copies
share invalidation through `refresh()`. Native trust is evaluated on every
connection on macOS and Windows.

Name resolution uses the system resolver. A timeout or cancellation releases
the caller while an outstanding lookup may finish in the background. Up to
16 lookups can be active at once.

Windows
-------
In order to pass variables to [Visual Studio](http://www.visualstudio.com/en-us/products/visual-studio-express-vs.aspx), you need to declare the following environment variable:
* XSTL_PATH (for example: `C:\WORK\github\xStl`)

> To add environment variables:
>> * Right-click **My Computer**, and then click **Properties**.
>> * Click the **Advanced** tab.
>> * Click **Environment variables**.
>> * Click one of the following options, for either a user or a system variable:
>>    * Click *New* to add a new variable name (e.g. `XSTL_PATH`) and value (e.g. `C:\WORK\github\xStl`).
>>    * Click an existing variable, and then click *Edit* to change its name or value.
>>    * Click an existing variable, and then click *Delete* to remove it.

In order to build the xStl library, open the `xStl.sln` solution with [Visual Studio](http://www.visualstudio.com/en-us/products/visual-studio-express-vs.aspx).
In Visual Studio's configuration manager, choose the desired build configuration (Win32/x64/Debug/Release) and build `xStl` or `xStlTests`.

Linux / macOS
-------------
### Compilation Shortcut (build.sh script)
In order to compile xStl you can simply run `build.sh`:
```
#!/bin/sh
PWD=`pwd`
./autogen.sh && ./configure [--prefix=${PWD}/out] [--enable-debug] [--enable-unicode] [--enable-tests] && make -j4 && make install
```

### Compile
1. Run `./autogen.sh` in order to generate the `configure` script.
2. Run `./configure` to generate `Makefile` (see the **Configure Arguments** section, below).
3. Run `make` and `make install`.

#### Configure Arguments
* --enable-debug      Compile with debugging flags
* --enable-unicode    Compile with UNICODE support
* --enable-tests      Compile xStl_tests

### Cross-Compile
In order to cross-compile (ARM, for example):
```
./autogen.sh
./configure --build= --host=arm-none-linux-gnueabi
```
Please note that the cross-compiler `bin` folder must be in your PATH (e.g. `arm-none-linux-gnueabi-g++`).

Character encoding
==================
Use `cString16` for Unicode text. The built-in `cCodePage` converts between
UTF-16 and 52 single-byte encodings. See `Include/xStl/data/codepage.h` for
the numeric IDs. These tables require no runtime dependencies.

For named multibyte encodings, install ICU and configure CMake with
`-DXSTL_ICU=ON`. The optional `cTextCodec` converts between UTF-16 and
ICU encodings such as Shift_JIS, Big5, GB18030 and EUC-KR. Malformed input
and unrepresentable characters fail conversion. The destination is preserved
on failure. Run `ctest --test-dir build -R xStlCodecTests` after building.

API Documentation
=================
The API reference is generated with [Doxygen](https://www.doxygen.nl/) from the
comments in `Include/xStl`. Install Doxygen (the documentation was generated and
checked with version 1.18.0), then run:

```
# Windows (PowerShell): winget install DimitriVanHeesch.Doxygen
powershell -File docs\build-docs.ps1

# Linux / macOS (GNU make)
make -f docs/Makefile docs-all
```

The HTML pages are written to `docs/build/html` (open `index.html`) and the XML
to `docs/build/xml` (for Sphinx/Breathe and similar tools). Other targets:
`docs-html`, `docs-xml`, `docs-api` (HTML and XML), `docs-pdf` (PDF manual, needs a\nLaTeX installation: `pdflatex`, `makeindex`, `epstopdf`), `docs-check` (fails on any
Doxygen warning) and `docs-clean`. See `docs/README.md` for the details.

License
=======
Please see the LICENSE file
