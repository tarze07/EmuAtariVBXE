set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER arm-linux-gnueabihf-g++)
set(CMAKE_STRIP arm-linux-gnueabihf-strip)

set(CMAKE_LIBRARY_ARCHITECTURE arm-linux-gnueabihf)
set(SDL2_DIR /usr/lib/arm-linux-gnueabihf/cmake/SDL2 CACHE PATH "SDL2 armhf CMake dir")
set(CMAKE_PREFIX_PATH /usr/lib/arm-linux-gnueabihf/cmake /usr/arm-linux-gnueabihf)

set(ENV{PKG_CONFIG_LIBDIR} "/usr/lib/arm-linux-gnueabihf/pkgconfig:/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "/usr/lib/arm-linux-gnueabihf/pkgconfig")

set(CMAKE_C_FLAGS_INIT "-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS_INIT "-march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "armhf")
