add_executable(test_api test_api.cc)
target_link_libraries(test_api picoseeder)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(test_api PRIVATE -std=c++20 -Wall -Wextra -Wpedantic -Werror)
endif()

add_test(
  NAME test_api
  COMMAND $<TARGET_FILE:test_api>
)

add_executable(test_seeds_feeder test_seeds_feeder.cc)
target_link_libraries(test_seeds_feeder picoseeder)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(test_seeds_feeder PRIVATE -std=c++20 -Wall -Wextra -Wpedantic -Werror)
endif()

find_package(Python 3.11 COMPONENTS Interpreter REQUIRED)
add_test(
  NAME test_seeds
  COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_seeds.py $<TARGET_FILE:test_seeds_feeder>
)
