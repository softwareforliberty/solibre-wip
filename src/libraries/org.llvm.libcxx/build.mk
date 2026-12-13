# The C++ runtime's build settings (gui-toolchain R4, R5, R46): variables
# only, no rules. The Makefile includes this after paths.mk.

# The loader's folder is <bundle>/<abi major>.
LIBCXX_ABI_MAJOR := 1
LIBCXX_LIB := libc++.so.1

# What the target and native builds share. libc++abi is built as a static
# archive and merged into the shared libc++.so.1, so there is no libc++abi.so,
# no static libc++ and no unwinder. Exceptions and RTTI are off in both
# libraries, and the fast hardening mode is the default, so no source file
# sets it (R4).
LIBCXX_CMAKE_OPTIONS := \
    -DCMAKE_BUILD_TYPE=Release \
    -DLLVM_ENABLE_RUNTIMES='libcxx;libcxxabi' \
    -DLIBCXX_ENABLE_EXCEPTIONS=OFF \
    -DLIBCXX_ENABLE_RTTI=OFF \
    -DLIBCXXABI_ENABLE_EXCEPTIONS=OFF \
    -DLIBCXX_ENABLE_SHARED=ON \
    -DLIBCXX_ENABLE_STATIC=OFF \
    -DLIBCXXABI_ENABLE_SHARED=OFF \
    -DLIBCXXABI_ENABLE_STATIC=ON \
    -DLIBCXXABI_INSTALL_STATIC_LIBRARY=OFF \
    -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON \
    -DLIBCXXABI_USE_LLVM_UNWINDER=OFF \
    -DLIBCXX_HARDENING_MODE=fast \
    -DLIBCXX_INCLUDE_TESTS=OFF \
    -DLIBCXX_INCLUDE_BENCHMARKS=OFF \
    -DLIBCXXABI_INCLUDE_TESTS=OFF

# The target build only: x86-64 Linux with musl and libgcc. There is no
# libatomic, libgcc_s, libpthread or librt to link, as musl's libc.so holds
# the threads and the clock and x86-64 has the atomics, and no
# __cxa_thread_atexit_impl, which only glibc has. The try-compiles build a
# static library, as the cross compiler has no C runtime to link a program
# against until the sysroot is complete.
LIBCXX_TARGET_OPTIONS := \
    -DCMAKE_SYSTEM_NAME=Linux \
    -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
    -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DCMAKE_AR=/usr/bin/llvm-ar-18 \
    -DCMAKE_RANLIB=/usr/bin/llvm-ranlib-18 \
    -DLLVM_DEFAULT_TARGET_TRIPLE=x86_64-unknown-linux-musl \
    -DLIBCXX_HAS_MUSL_LIBC=ON \
    -DLIBCXX_HAS_ATOMIC_LIB=OFF \
    -DLIBCXX_HAS_PTHREAD_LIB=OFF \
    -DLIBCXX_HAS_RT_LIB=OFF \
    -DLIBCXXABI_HAS_PTHREAD_LIB=OFF \
    -DLIBCXXABI_HAS_RT_LIB=OFF \
    -DLIBCXXABI_HAS_ATOMIC_LIB=OFF \
    -DLIBCXXABI_HAS_GCC_S_LIB=OFF \
    -DLIBCXXABI_HAS_CXA_THREAD_ATEXIT_IMPL=OFF

# The native build: the build image's own architecture and C library, with no
# option of its own.
LIBCXX_NATIVE_OPTIONS :=

# <path in src>:<name in the bundle>
LIBCXX_LICENCES := libcxx/LICENSE.TXT:LICENSE.TXT
