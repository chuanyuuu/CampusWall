cmake_minimum_required(VERSION 3.16)
project(campuswall CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

file(GLOB_RECURSE SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

find_package(cpp-jwt CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(Drogon CONFIG REQUIRED)

add_executable(campuswall ${SOURCES})

target_include_directories(campuswall PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
target_link_libraries(campuswall PRIVATE  
    SQLite3_lib 
    Drogon::Drogon 
    cpp-jwt::cpp-jwt
    OpenSSL::SSL 
    OpenSSL::Crypto)

target_compile_options(campuswall PRIVATE
    -Wall -Wextra
)