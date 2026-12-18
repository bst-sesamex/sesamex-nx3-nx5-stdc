cmake_minimum_required(VERSION 3.15)
project(demo VERSION 0.0.1)

set(CMAKE_INSTALL_PREFIX ${CMAKE_CURRENT_SOURCE_DIR}/app)

# Use modern CMake to set language standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optimization and NDEBUG (avoid passing link flags to compile phase)
add_compile_options(-O3 -DNDEBUG)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|AARCH64|ARM64)$")
  add_compile_options(-march=armv8.2-a+fp16)
endif()

set(CMAKE_BUILD_TYPE Release)
# # Enable AddressSanitizer
# # -static-libasan is specific to GCC. Clang uses -fsanitize=address directly.
# if(CMAKE_CXX_COMPILER_ID MATCHES "GNU" OR CMAKE_C_COMPILER_ID MATCHES "GNU")
#   set(SANITIZER_LIST -fsanitize=address -static-libasan)
# elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_C_COMPILER_ID MATCHES "Clang")
#   set(SANITIZER_LIST -fsanitize=address -fno-omit-frame-pointer)
# else()
#   set(SANITIZER_LIST -fsanitize=address)
# endif()

# if(SANITIZER_LIST)
#   add_compile_options(${SANITIZER_LIST})

#   # Convert list to space-separated string for linker flags
#   string(REPLACE ";" " " SANITIZER_FLAGS "${SANITIZER_LIST}")
  
#   foreach(_link_var IN ITEMS CMAKE_EXE_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS CMAKE_MODULE_LINKER_FLAGS)
#     # Avoid duplication
#     if(NOT "${${_link_var}}" MATCHES "fsanitize=address")
#       set(${_link_var} "${${_link_var}} ${SANITIZER_FLAGS}")
#     endif()
#   endforeach()
# endif()

find_package(OpenCV REQUIRED)

# BSNN v1.0.9 development package: usr/include/bsnn.h + usr/lib/libbsnnrt.so.
# DEVICE selects the target label; select the cross-toolchain separately.
set(DEVICE "A1000B" CACHE STRING "Target device")
set(DEVICE_RUNTIME_DIR "" CACHE PATH "Directory containing the BSNN v1.0.9 usr directory")
if(EXISTS "${DEVICE_RUNTIME_DIR}/usr/include/bsnn.h")
    set(BSNN_RUNTIME_ROOT "${DEVICE_RUNTIME_DIR}/usr")
else()
    set(BSNN_RUNTIME_ROOT "${DEVICE_RUNTIME_DIR}")
endif()
if(NOT EXISTS "${BSNN_RUNTIME_ROOT}/include/bsnn.h")
    message(FATAL_ERROR "Set -DDEVICE_RUNTIME_DIR to a BSNN development package containing include/bsnn.h.")
endif()
find_library(BSNNRT_LIBRARY NAMES bsnnrt
    PATHS "${BSNN_RUNTIME_ROOT}/lib" "${BSNN_RUNTIME_ROOT}/lib64" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
find_library(BSRPC_LIBRARY NAMES bsrpc
    PATHS "${BSNN_RUNTIME_ROOT}/lib" "${BSNN_RUNTIME_ROOT}/lib64" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
if(NOT BSNNRT_LIBRARY)
    message(FATAL_ERROR "BSNN runtime directory must contain libbsnnrt.so (under lib/ or lib64/)")
endif()
set(BSNN_LINK_LIBS "${BSNNRT_LIBRARY}")
if(BSRPC_LIBRARY)
    list(APPEND BSNN_LINK_LIBS "${BSRPC_LIBRARY}")
endif()
message(STATUS "DEVICE=${DEVICE}, BSNN runtime=${DEVICE_RUNTIME_DIR}, lib=${BSNNRT_LIBRARY}")
include_directories(
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${BSNN_RUNTIME_ROOT}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/usr/include"
    ${OpenCV_INCLUDE_DIRS}
)

aux_source_directory(${CMAKE_CURRENT_SOURCE_DIR}/src sources)
add_executable(stdc ${sources})
# Use board-installed runtime libraries, not host reference-package paths.
set_target_properties(stdc PROPERTIES SKIP_BUILD_RPATH TRUE)

target_link_libraries(stdc ${OpenCV_LIBS} ${BSNN_LINK_LIBS} pthread)

# Ubuntu Jammy ARM64 SDKs store libblas.so.3 / liblapack.so.3 (indirectly
# required by OpenCV -> GDAL -> Armadillo/ARPACK/SuperLU) in subdirectories
# managed via update-alternatives. Pass -rpath-link so the cross-linker finds
# them at link time without embedding host RPATH into the target binary.
set(_SDK_SYSROOT "${CMAKE_SYSROOT}")
if(NOT _SDK_SYSROOT AND DEFINED ENV{SDKTARGETSYSROOT})
    set(_SDK_SYSROOT "$ENV{SDKTARGETSYSROOT}")
endif()
if(_SDK_SYSROOT)
    foreach(_rpath_dir
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu/atlas"
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu/blas"
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu/lapack"
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu/openblas-pthread"
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu/openblas-serial"
        "${_SDK_SYSROOT}/usr/lib/aarch64-linux-gnu"
        "${_SDK_SYSROOT}/lib"
    )
        if(IS_DIRECTORY "${_rpath_dir}")
            target_link_options(stdc PRIVATE "-Wl,-rpath-link,${_rpath_dir}")
        endif()
    endforeach()
endif()

# Optionally strip the binary at link time (matches previous -s intent)
target_link_options(stdc PRIVATE $<$<CONFIG:Release>:-s>)
install(TARGETS stdc DESTINATION ${CMAKE_CURRENT_SOURCE_DIR}/../app_bsnn109)
