# Included by the isolated Switch build only. Keep -g for crash analysis while
# making the linker build ID independent of the temporary source and SDK paths.
if(PLATFORM_SWITCH AND NOT PLATFORM_SWITCH2 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(
        "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=/src/Moonlight-Switch"
        "-ffile-prefix-map=$ENV{DEVKITPRO}=/opt/devkitpro")
endif()
