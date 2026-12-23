# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0

find_program(make_tool NAMES gmake make REQUIRED)
execute_process(COMMAND verilator --getenv VERILATOR_ROOT
    OUTPUT_VARIABLE verilator_root OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)

# Compile each real top once, keeping its generated DPI layouts together.
function(add_rtl top trace)
    set(rtl "${SIM_OUT}/rtl-${top}")
    set(obj "${SIM_OUT}/obj-${top}")
    set(objects "${obj}/VTop__ALL.a" "${obj}/verilated.o" "${obj}/verilated_dpi.o" "${obj}/verilated_threads.o")
    set(sources "${PROJECT_SOURCE_DIR}/dpi_c/soft_mem/dpi_codec.cpp"
                "${PROJECT_SOURCE_DIR}/dpi_c/soft_mem/softmem_dpi.cpp")
    if(trace)
        list(APPEND objects "${obj}/verilated_fst_c.o")
        set(probes "${rtl}/probe_layout.hpp" "${rtl}/probes.cpp")
        list(APPEND sources ${probes} verilator.cpp "${PROJECT_SOURCE_DIR}/dpi_c/probe/probe.cpp"
             "${PROJECT_SOURCE_DIR}/dpi_c/bind.cpp" "${PROJECT_SOURCE_DIR}/session/profile.cpp")
    endif()
    add_custom_target(generate_${top}
        COMMAND "${make_tool}" -f "${PROJECT_SOURCE_DIR}/mk/verilator.mk"
            "OUT=${SIM_OUT}" "JOBS=${JOBS}" "FST=${trace}" "RTL_OPT=${RTL_OPT}"
            "RTL_THREADS=${RTL_THREADS}" "MILL=${MILL}" "CXX=${CMAKE_CXX_COMPILER}" "${obj}/built"
        BYPRODUCTS ${objects} ${probes} "${rtl}/softmem_layout.hpp"
        JOB_POOL rtl_pool WORKING_DIRECTORY "${root}" VERBATIM)
    add_library(${top} OBJECT EXCLUDE_FROM_ALL ${sources})
    add_dependencies(${top} generate_${top})
    target_include_directories(${top} PUBLIC "${rtl}" "${obj}" "${PROJECT_SOURCE_DIR}/dpi_c/soft_mem")
    target_include_directories(${top} SYSTEM PUBLIC "${verilator_root}/include" "${verilator_root}/include/vltstd")
    if(trace)
        target_compile_definitions(${top} PUBLIC EMU_TRACE_FST VM_TRACE=1 VM_TRACE_FST=1 ANSER_RTL_THREADS=${RTL_THREADS})
    endif()
    target_link_libraries(${top} PUBLIC ${objects} rtlsim exu_dpi ZLIB::ZLIB)
endfunction()

add_rtl(AmSimTop 1)
add_rtl(FrontendBackendSimTop 1)
add_rtl(BackendSimTop 0)
target_compile_definitions(AmSimTop PRIVATE ANSER_SYSTEM_TOP)
add_executable(ansercore "${PROJECT_SOURCE_DIR}/main.cpp" "${PROJECT_SOURCE_DIR}/service/monitor/system_monitor.cpp")
target_link_libraries(ansercore PRIVATE AmSimTop ${CONFIG_DRAM_BACKEND})
install(TARGETS ansercore RUNTIME DESTINATION bin)
install(FILES "${PROJECT_SOURCE_DIR}/ext/softfloat/LICENSE" DESTINATION share/ansercore RENAME SoftFloat-LICENSE)
