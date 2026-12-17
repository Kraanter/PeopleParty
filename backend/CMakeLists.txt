cmake_minimum_required(VERSION 3.12)
cmake_policy(SET CMP0091 NEW)

project(PeopleParty-Backend)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED True)

### Sanitizers ###
# Opt-in sanitizer build, e.g. -DPP_SANITIZER=thread or -DPP_SANITIZER=address,undefined.
# TSan and ASan can't be combined: use a separate build directory for each.
# Conan's prebuilt dependencies (uSockets, Box2D, zlib) are not instrumented.
set(PP_SANITIZER "" CACHE STRING "Sanitizer(s) to build with: thread | address | undefined (comma-combine, e.g. address,undefined)")
set_property(CACHE PP_SANITIZER PROPERTY STRINGS "" thread address undefined "address,undefined")
if(PP_SANITIZER)
    if(PP_SANITIZER MATCHES "thread" AND PP_SANITIZER MATCHES "address")
        message(FATAL_ERROR "PP_SANITIZER: TSan and ASan can't be combined, use separate build directories")
    endif()
    add_compile_options(-fsanitize=${PP_SANITIZER} -fno-omit-frame-pointer -g)
    # Tests skip their wall-clock checks (the scenarios' tick time) on these much slower builds
    add_compile_definitions(PP_SANITIZED=1)
    add_link_options(-fsanitize=${PP_SANITIZER})
    if(PP_SANITIZER MATCHES "address")
        # Lets a baseline run keep going after a report with ASAN_OPTIONS=halt_on_error=0
        add_compile_options(-fsanitize-recover=address)
    endif()
    message(STATUS "PP_SANITIZER: building with -fsanitize=${PP_SANITIZER}")
endif()

### Dependencies ###
find_package(uwebsockets REQUIRED)
find_package(doctest REQUIRED)
find_package(flatbuffers REQUIRED)
find_package(box2d REQUIRED)

### Core ###
# Every source file except main.cpp, compiled once and shared by the server and the tests.
# An OBJECT library (not STATIC) so no unreferenced object file is ever dropped at link time.
set(backend_source_dir ${CMAKE_CURRENT_SOURCE_DIR}/src)

file(GLOB_RECURSE core_sources
        ${backend_source_dir}/*.cpp
        ${backend_source_dir}/*.h
)
list(FILTER core_sources EXCLUDE REGEX "/src/main\\.cpp$")

add_library(PeopleParty-Core OBJECT ${core_sources})
target_link_libraries(PeopleParty-Core PUBLIC
        uwebsockets::uwebsockets
        flatbuffers::flatbuffers
        box2d::box2d
)

### Server ###
add_executable(PeopleParty-Backend ${backend_source_dir}/main.cpp)
target_link_libraries(PeopleParty-Backend PRIVATE PeopleParty-Core)

### Tests ###
# Doctest binary: tests/*.cpp plus the core. It reads no files, so it runs from any directory.
file(GLOB test_sources ${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp)

add_executable(Tests ${test_sources})
target_link_libraries(Tests PRIVATE PeopleParty-Core doctest::doctest)

enable_testing()
add_test(NAME backend-tests COMMAND Tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
