# Use the host Python in a native multilib build. Select the i686 ABI
# before CMake checks the compiler or configures dependencies.
set(CMAKE_C_FLAGS_INIT "-m32 -march=i686")
set(CMAKE_CXX_FLAGS_INIT "-m32 -march=i686")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-m32")

# Search the Arch and CachyOS multilib paths for i686 libraries.
set(ENV{PKG_CONFIG_LIBDIR} "/usr/lib32/pkgconfig:/usr/share/pkgconfig")
list(PREPEND CMAKE_LIBRARY_PATH /usr/lib32)
list(APPEND CMAKE_IGNORE_PATH /usr/lib /usr/lib64 /lib /lib64)
