# Test-only include for a separate 5a53717d checkout. Use the same compiler
# flags and packet drop hook as the Foundation fixture, without changing the
# upstream submodule or adding Foundation support to the baseline.
cmake_minimum_required(VERSION 3.19)
include("${CMAKE_CURRENT_LIST_DIR}/../../scripts/foundation-build.cmake")

function(prepare_baseline_queue)
    if(NOT PLATFORM_SWITCH OR PLATFORM_SWITCH2 OR EXISTS "${CMAKE_SOURCE_DIR}/app/src/foundation")
        message(FATAL_ERROR "Use the disposable upstream Switch 1 checkout")
    endif()
    get_target_property(sources moonlight-common-c SOURCES)
    if(NOT "src/RtpVideoQueue.c" IN_LIST sources)
        message(FATAL_ERROR "Check the baseline common-c revision")
    endif()
    set(queue "${CMAKE_BINARY_DIR}/extern/baseline-loss/RtpVideoQueue.c")
    configure_file("${CMAKE_SOURCE_DIR}/extern/moonlight-common-c/src/RtpVideoQueue.c"
                   "${queue}" COPYONLY)
    list(REMOVE_ITEM sources "src/RtpVideoQueue.c")
    set_property(TARGET moonlight-common-c PROPERTY SOURCES "${sources};${queue}")
endfunction()
cmake_language(DEFER CALL prepare_baseline_queue)
