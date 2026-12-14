cmake_minimum_required(VERSION 3.12 FATAL_ERROR)

project(picoseeder LANGUAGES CXX)

option(PICOSEEDER_ENABLE_TEST "Enable test targets" ${PROJECT_IS_TOP_LEVEL})

add_library(picoseeder INTERFACE picoseeder.h)
install(
  TARGETS picoseeder
  INCLUDES DESTINATION include
)
install(
  FILES picoseeder.h
  DESTINATION include
)

target_include_directories(
  picoseeder INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
)
target_compile_features(
  picoseeder INTERFACE
  cxx_std_20
)

if(PICOSEEDER_ENABLE_TEST)
  enable_testing()
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/tests)
endif()
