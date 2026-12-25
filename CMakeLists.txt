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
find_package(CURL REQUIRED)
find_package(Threads REQUIRED)

# ===== TencentCloud SES SDK =====
set(SDK_ROOT "/usr/local" CACHE PATH "TencentCloud SDK install prefix")

find_library(SES_LIB
    NAMES tencentcloud-sdk-cpp-ses
    PATHS ${SDK_ROOT}/lib
    NO_DEFAULT_PATH
)
find_library(SES_CORE_LIB
    NAMES tencentcloud-sdk-cpp-core
    PATHS ${SDK_ROOT}/lib
    NO_DEFAULT_PATH
)

if(NOT SES_LIB OR NOT SES_CORE_LIB)
    message(FATAL_ERROR
        "TencentCloud SES SDK not found under ${SDK_ROOT}/lib.\n"
        "Make sure you ran: sudo ./build.sh install")
endif()

add_executable(campuswall ${SOURCES})

foreach(res sql config www)
    if(EXISTS ${CMAKE_SOURCE_DIR}/${res})
        add_custom_target(copy_${res}_assets ALL
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                    ${CMAKE_SOURCE_DIR}/${res}
                    ${CMAKE_BINARY_DIR}/${res}
            COMMENT "Copying ${res}/ to build directory")
        add_dependencies(campuswall copy_${res}_assets)
    endif()
endforeach()


target_include_directories(campuswall PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)
# SDK 头文件用 SYSTEM，避免 -Wall -Wextra 对第三方头文件报警告
target_include_directories(campuswall SYSTEM PRIVATE
    "${SDK_ROOT}/include"
)

target_link_libraries(campuswall PRIVATE
    SQLite3_lib
    Drogon::Drogon
    cpp-jwt::cpp-jwt
    OpenSSL::SSL
    OpenSSL::Crypto
    CURL::libcurl
    Threads::Threads
    ${SES_LIB}
    ${SES_CORE_LIB}
)

set_target_properties(campuswall PROPERTIES
    BUILD_RPATH "${SDK_ROOT}/lib"
    INSTALL_RPATH "${SDK_ROOT}/lib"
)

target_compile_options(campuswall PRIVATE
    -Wall -Wextra
)