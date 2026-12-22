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
target_link_libraries(campuswall PRIVATE  
    SQLite3_lib 
    Drogon::Drogon 
    cpp-jwt::cpp-jwt
    OpenSSL::SSL 
    OpenSSL::Crypto
  CURL::libcurl)

target_compile_options(campuswall PRIVATE
    -Wall -Wextra
)