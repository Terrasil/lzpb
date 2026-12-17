cmake_minimum_required(VERSION 3.25)
project(LZPB VERSION 1.0.0 LANGUAGES CXX)

set(LZPB_BATCH_SIZE 32 CACHE STRING "Commands per batch, 0 to 128")
if(NOT LZPB_BATCH_SIZE MATCHES "^(0|[1-9][0-9]*)$" OR LZPB_BATCH_SIZE GREATER 128)
    message(FATAL_ERROR "LZPB_BATCH_SIZE must be an integer from 0 to 128")
endif()

set(TE_CXX_STANDARD 26 CACHE STRING "C++ language standard for LZPB")
set_property(CACHE TE_CXX_STANDARD PROPERTY STRINGS 23 26)
option(TE_NATIVE "Optimize for the current host with GCC or Clang" OFF)

add_library(te_compression INTERFACE)
add_library(lzpb::lzpb ALIAS te_compression)
add_library(LZPB::LZPB ALIAS te_compression)
add_library(te::compression ALIAS te_compression)
add_library(te::lzpb ALIAS te_compression)
add_library(te::lzpb8 ALIAS te_compression)
add_library(LZPB8::LZPB8 ALIAS te_compression)

target_include_directories(te_compression INTERFACE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_compile_features(te_compression INTERFACE cxx_std_${TE_CXX_STANDARD})
target_compile_definitions(te_compression INTERFACE LZPB_BATCH_SIZE=${LZPB_BATCH_SIZE})
if(TE_NATIVE AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(te_compression INTERFACE -march=native)
endif()
