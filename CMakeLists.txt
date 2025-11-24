# CMakeList.txt : CMake project for DepConvolver, include source and define
# project specific logic here.
#
cmake_minimum_required (VERSION 3.8)

#SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -funsafe-math-optimizations -mfpu=neon")
#SET(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -funsafe-math-optimizations")

project ("da_player")
add_subdirectory(daes67)

# Add source to this project's executable.
add_executable (da_player da_player.cpp )
target_link_libraries(da_player daes67 "rt" "pthread")

