cmake_minimum_required(VERSION 3.20)

project(conjunction LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_library(conjunction_types INTERFACE)
target_include_directories(conjunction_types INTERFACE include)

# Screening does not link catalog or reference. A test of screen needs no network.
add_library(conjunction_screening STATIC
  src/screening/screen.cpp
  src/screening/propagate.cpp
  src/screening/third_party/sgp4.c)
target_link_libraries(conjunction_screening PUBLIC conjunction_types)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  set_source_files_properties(src/screening/third_party/sgp4.c PROPERTIES
    COMPILE_OPTIONS "-w")
endif()

add_library(conjunction_report STATIC src/report/match.cpp)
target_link_libraries(conjunction_report PUBLIC conjunction_types)

find_package(CURL REQUIRED)

add_library(conjunction_catalog STATIC src/catalog/refresh.cpp)
target_link_libraries(conjunction_catalog PUBLIC conjunction_types CURL::libcurl)

add_library(conjunction_reference STATIC
  src/reference/due.cpp
  src/reference/horizons.cpp)
target_link_libraries(conjunction_reference PUBLIC conjunction_types CURL::libcurl)

add_executable(conjunction src/main.cpp)
target_link_libraries(conjunction PRIVATE
  conjunction_catalog
  conjunction_reference
  conjunction_screening
  conjunction_report)

enable_testing()

add_executable(screening_test tests/screen_test.cpp)
target_link_libraries(screening_test PRIVATE conjunction_screening)
add_test(NAME screening_test COMMAND screening_test)

add_executable(catalog_test tests/catalog_test.cpp)
target_link_libraries(catalog_test PRIVATE conjunction_catalog)
add_test(NAME catalog_test COMMAND catalog_test)

add_executable(reference_test tests/reference_test.cpp)
target_link_libraries(reference_test PRIVATE conjunction_reference)
add_test(NAME reference_test COMMAND reference_test)
