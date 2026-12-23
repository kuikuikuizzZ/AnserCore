# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

cmake_minimum_required(VERSION 3.20)
project(AnserCoreSim LANGUAGES C CXX)
get_filename_component(root "${PROJECT_SOURCE_DIR}/.." ABSOLUTE)
if(EXISTS "${root}/.config")
    include("${root}/cmake/Kconfig.cmake")
else()
    set(CONFIG_DRAM_BACKEND simple)
endif()
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endif()
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
set(DRAM_SRC "${root}/install/repo/DRAMsim3" CACHE PATH "DRAMsim3 source")
set(JOBS 4 CACHE STRING "Parallel RTL compilation jobs")
set(RTL_THREADS 1 CACHE STRING "Verilator model threads")
set(RTL_OPT "-O1" CACHE STRING "Generated RTL optimization")
set(SIM_OUT "${PROJECT_BINARY_DIR}" CACHE PATH "Generated RTL and ABI output")
set(MILL "mill -i" CACHE STRING "Mill command")
separate_arguments(mill_command UNIX_COMMAND "${MILL}")
set_property(GLOBAL PROPERTY JOB_POOLS rtl_pool=1)
include_directories("${PROJECT_SOURCE_DIR}" model/soft_mem/include)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Werror>")

# Keep third-party C sources isolated from the C++ executable and tests.
file(GLOB float_sources CONFIGURE_DEPENDS ext/softfloat/*.c)
add_library(softfloat STATIC ${float_sources})
target_compile_features(softfloat PRIVATE c_std_11)
target_compile_definitions(softfloat PRIVATE THREAD_LOCAL=_Thread_local INTERFACE THREAD_LOCAL=thread_local)
target_include_directories(softfloat SYSTEM PUBLIC ext/softfloat)
add_library(softfu STATIC model/soft_fu/src/softbju.cpp model/soft_fu/src/softbku.cpp
    model/soft_fu/src/softfp.cpp model/soft_fu/src/softint.cpp)
target_link_libraries(softfu PUBLIC softfloat)
target_include_directories(softfu PUBLIC model/soft_fu/include)
file(GLOB_RECURSE scala_inputs CONFIGURE_DEPENDS "${root}/ansercore/src/*.scala" scala/*.scala)
set(exu_dir "${SIM_OUT}/exu-dpi")
add_custom_command(OUTPUT "${exu_dir}/exu_opcodes.hpp"
    COMMAND ${mill_command} ansercore.runMain ansercore.backend.exu.ExuDpiCatalog "${exu_dir}"
    WORKING_DIRECTORY "${root}" DEPENDS ${scala_inputs} "${root}/build.mill"
    JOB_POOL rtl_pool VERBATIM)
add_library(exu_dpi STATIC dpi_c/exu/exu_dispatch.cpp dpi_c/exu/exu_dpi.cpp "${exu_dir}/exu_opcodes.hpp")
target_include_directories(exu_dpi PRIVATE "${exu_dir}")
target_link_libraries(exu_dpi PUBLIC softfu)

add_library(softmem STATIC model/soft_mem/src/isa.cpp model/soft_mem/src/issue.cpp
    model/soft_mem/src/load.cpp model/soft_mem/src/lsq.cpp model/soft_mem/src/memory.cpp
    model/soft_mem/src/model.cpp model/soft_mem/src/non_spec.cpp)
add_library(rtlsim STATIC session/options.cpp session/session.cpp service/services.cpp
    service/lightsss/lightsss.cpp service/memory/memory.cpp service/memory/rtl_sim_memory.cpp
    service/memory/translation.cpp service/monitor/am_halt_monitor.cpp service/monitor/trace.cpp service/monitor/statistics.cpp
    model/mmu/mmu.cpp model/mmu/ptw.cpp model/mmu/pmp.cpp model/mmu/pma.cpp
    model/icache/refill.cpp model/device/address_map/device_bus.cpp model/device/clint/clint.cpp
    model/device/plic/plic.cpp model/device/uart/uart.cpp
    dpi_c/memory/dpi_memory.cpp dpi_c/dram/dpi_dram.cpp dpi_c/mmu/dpi_mmu.cpp)
target_link_libraries(rtlsim PUBLIC softmem Threads::Threads)
add_library(simple STATIC model/dram/simple/simple.cpp)

if(EXISTS "${DRAM_SRC}/CMakeLists.txt")
    set(dram_build "${PROJECT_BINARY_DIR}/dram")
    set(dram_lib "${dram_build}/libdramsim3.a")
    add_custom_target(dram_build
        COMMAND ${CMAKE_COMMAND} -S "${DRAM_SRC}" -B "${dram_build}" -DCOSIM=ON
        COMMAND ${CMAKE_COMMAND} --build "${dram_build}" --target dramsim3 --parallel ${JOBS}
        BYPRODUCTS "${dram_lib}" JOB_POOL rtl_pool VERBATIM)
    set(dram_headers "${DRAM_SRC}/src")
else()
    set(dram_lib "${root}/install/lib/libdramsim3.a")
    set(dram_headers "${root}/install/include")
endif()
add_library(dramsim3 STATIC EXCLUDE_FROM_ALL model/dram/dramsim3/dramsim3.cpp)
if(EXISTS "${dram_headers}/cosimulation.h")
    target_compile_definitions(dramsim3 PRIVATE EMU_DRAMSIM3)
else()
    add_custom_target(missing_dramsim3
        COMMAND ${CMAKE_COMMAND} -E echo "DRAMSim3 missing. Set DRAM_SRC to its source directory or run just setup."
        COMMAND ${CMAKE_COMMAND} -E false)
    add_dependencies(dramsim3 missing_dramsim3)
endif()
target_include_directories(dramsim3 SYSTEM PRIVATE "${dram_headers}")
target_link_libraries(dramsim3 PUBLIC "${dram_lib}")
if(TARGET dram_build)
    add_dependencies(dramsim3 dram_build)
endif()
if(NOT CONFIG_DRAM_BACKEND MATCHES "^(simple|dramsim3)$")
    message(FATAL_ERROR "Invalid DRAM backend; check just menuconfig")
endif()
add_subdirectory(platform/verilator)
add_subdirectory(tests EXCLUDE_FROM_ALL)
