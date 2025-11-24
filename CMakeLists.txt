# CMakeList.txt : CMake project for DepConvolver, include source and define
# project specific logic here.
#
cmake_minimum_required (VERSION 3.8)
set(CMAKE_CXX_STANDARD 11)

#SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -funsafe-math-optimizations -mfpu=neon")
#SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -funsafe-math-optimizations")
SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -funsafe-math-optimizations -O3 -flto")


#find_package(ALSA REQUIRED)
set(ALSA_INCLUDE_DIR "/usr/include")
set(ALSA_LIBRARY "/usr/lib/aarch64-linux-gnu/libasound.so")

project ("da_player")
add_subdirectory(daes67)
add_subdirectory(rtmidi)


# Add source to this project's executable.
add_executable (da_player da_player.cpp)
target_link_libraries(da_player daes67 rtmidi asound "rt" "pthread")

