cmake_minimum_required(VERSION 3.20)
project(arcCppAndLearnCpp CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        $<$<CONFIG:Debug>:-O0>
        $<$<CONFIG:Debug>:-g3>
        $<$<CONFIG:Debug>:-Wall>
        $<$<CONFIG:Debug>:-Wextra>
        $<$<CONFIG:Debug>:-fsanitize=address>
        $<$<CONFIG:Debug>:-fno-omit-frame-pointer>
    )
    add_link_options($<$<CONFIG:Debug>:-fsanitize=address>)
endif()

file(GLOB_RECURSE ARCCPP_SOURCES
    "${CMAKE_SOURCE_DIR}/arcCpp/*.cpp"
)

add_library(arcCpp_lib STATIC ${ARCCPP_SOURCES})
target_include_directories(arcCpp_lib PUBLIC
    "${CMAKE_SOURCE_DIR}"
)


add_executable(MindustryClient
    "${CMAKE_SOURCE_DIR}/idea/MindustryClient.cpp"
)
target_include_directories(MindustryClient PRIVATE
    "${CMAKE_SOURCE_DIR}/somethingLibrary/soloud/include"
)

add_executable(busy_server_arcnet_test
    "${CMAKE_SOURCE_DIR}/idea/busy_server_arcnet_test.cpp"
)

add_executable(mindustry_test_server
    "${CMAKE_SOURCE_DIR}/idea/MindustryTestServer.cpp"
)


find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

target_link_libraries(mindustry_test_server PRIVATE
    ZLIB::ZLIB
)

set(SOLOUD_LIB "${CMAKE_SOURCE_DIR}/somethingLibrary/soloud/libsoloud.a")


target_link_libraries(MindustryClient PRIVATE
    arcCpp_lib
    ${SOLOUD_LIB}
    ZLIB::ZLIB
    Threads::Threads
)


target_link_libraries(busy_server_arcnet_test PRIVATE
    arcCpp_lib
    Threads::Threads
    ZLIB::ZLIB
)
