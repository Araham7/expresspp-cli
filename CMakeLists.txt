cmake_minimum_required(VERSION 3.16)
project(expresspp-cli VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(EXPRESSPP_CLI_TESTS "Build the CLI tests" ON)

# no dependencies on purpose: the CLI is what installs everything else
add_library(expresspp_cli_core STATIC src/json.cc src/util.cc src/registry.cc src/project.cc)
target_include_directories(expresspp_cli_core PUBLIC src)
target_compile_options(expresspp_cli_core PRIVATE -Wall -Wextra)

add_executable(expresspp src/main.cc)
target_link_libraries(expresspp PRIVATE expresspp_cli_core)
target_compile_options(expresspp PRIVATE -Wall -Wextra)

if(EXPRESSPP_CLI_TESTS)
  enable_testing()
  add_executable(cli_unit_tests tests/unit.cc)
  target_link_libraries(cli_unit_tests PRIVATE expresspp_cli_core)
  add_test(NAME unit COMMAND cli_unit_tests)
endif()

include(GNUInstallDirs)
install(TARGETS expresspp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
