cmake_minimum_required(VERSION 3.20)
project(arcCppAndLearnCpp CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_FLAGS_DEBUG "-O2 -g -fsanitize=address -Wall")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -Wall")


include_directories(
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/somethingLibrary/soloud/include
)

file(GLOB_RECURSE ARCCPP_SOURCES
    "${CMAKE_SOURCE_DIR}/arcCpp/*.cpp"
)

add_library(arcCpp_lib STATIC ${ARCCPP_SOURCES})


add_executable(MindustryClient
    "${CMAKE_SOURCE_DIR}/idea/MindustryClient.cpp"
)

add_executable(busy_server_arcnet_test
    "${CMAKE_SOURCE_DIR}/idea/busy_server_arcnet_test.cpp"
)


find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

set(SOLOUD_LIB "${CMAKE_SOURCE_DIR}/somethingLibrary/soloud/libsoloud.a")


target_link_libraries(MindustryClient PRIVATE
    arcCpp_lib
    ${SOLOUD_LIB}
    ZLIB::ZLIB
    Threads::Threads
    SDL2
    asound
    -fsanitize=address
)


target_link_libraries(busy_server_arcnet_test PRIVATE
    arcCpp_lib
    Threads::Threads
    ZLIB::ZLIB
)
