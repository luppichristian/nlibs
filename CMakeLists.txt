cmake_minimum_required(VERSION 3.20)
project(nlibs LANGUAGES C)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
  set(NLIBS_TOP_LEVEL ON)
else()
  set(NLIBS_TOP_LEVEL OFF)
endif()

option(NLIBS_BUILD_EXAMPLES "Build the example programs" ${NLIBS_TOP_LEVEL})
option(NLIBS_BUILD_TESTS "Build and register the tests" ${NLIBS_TOP_LEVEL})
option(NLIBS_BUILD_CPP_TESTS "Build the optional C++ implementation test" OFF)

add_library(nlibs_arena INTERFACE)
add_library(nlibs::arena ALIAS nlibs_arena)
target_include_directories(nlibs_arena INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/headers")
target_compile_features(nlibs_arena INTERFACE c_std_11 cxx_std_11)

add_library(nlibs_term INTERFACE)
add_library(nlibs::term ALIAS nlibs_term)
target_include_directories(nlibs_term INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/headers")
target_compile_features(nlibs_term INTERFACE c_std_11 cxx_std_11)

if(NLIBS_BUILD_EXAMPLES)
  add_executable(arena_example examples/arena_example.c)
  target_link_libraries(arena_example PRIVATE nlibs::arena)

  add_executable(term_example examples/term_example.c)
  target_link_libraries(term_example PRIVATE nlibs::term)
endif()

if(NLIBS_BUILD_CPP_TESTS)
  enable_language(CXX)
  enable_testing()
  foreach(component IN ITEMS arena term)
    add_executable(test_cpp_${component} tests/test_cpp.cpp)
    # Each interface target must raise an older consumer to C++11 by itself.
    set_target_properties(test_cpp_${component} PROPERTIES
      CXX_STANDARD 98 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(test_cpp_${component} PRIVATE nlibs::${component})
    add_test(NAME cpp_${component} COMMAND test_cpp_${component})
  endforeach()
endif()

if(NLIBS_BUILD_TESTS)
  enable_testing()

  add_executable(test_arena tests/test_arena.c)
  target_link_libraries(test_arena PRIVATE nlibs::arena)
  add_test(NAME arena COMMAND test_arena)

  add_executable(test_term tests/test_term.c)
  target_link_libraries(test_term PRIVATE nlibs::term)
  add_test(NAME term COMMAND test_term)

  add_executable(test_term_pty tests/term_pty.c)
  target_link_libraries(test_term_pty PRIVATE nlibs::term)
  add_test(NAME term_pty COMMAND test_term_pty)
  set_tests_properties(term_pty PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 20)

  add_executable(test_linkage tests/linkage_impl.c tests/linkage_main.c)
  target_link_libraries(test_linkage PRIVATE nlibs::arena nlibs::term)
  add_test(NAME linkage COMMAND test_linkage)
endif()
