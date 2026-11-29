cmake_minimum_required(VERSION 3.16)

# Tulip Studio: every app in modules/ (each with an app.json) in one firmware,
# run together in the Studio or one at a time on its own.
set(TULIP_ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)
set(EXTRA_COMPONENT_DIRS ${TULIP_ROOT}/components ${TULIP_ROOT}/modules)
set(SDKCONFIG_DEFAULTS "${TULIP_ROOT}/components/tulip_hal/sdkconfig.tulip;sdkconfig.defaults")
# the version and the commit it was built from (shown by the launcher and the
# web page's FIRMWARE tab), so you can tell which build a Tulip is running
execute_process(COMMAND git rev-parse --short=7 HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
                OUTPUT_VARIABLE build_commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
# a new commit re-runs this (and so the version), even in an existing build folder
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../.git/logs/HEAD")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../.git/logs/HEAD")
elseif(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../../.git/logs/HEAD")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/../../.git/logs/HEAD")
endif()
if(build_commit)
    set(PROJECT_VER "2.2.0-${build_commit}")
else()
    set(PROJECT_VER "2.2.0")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(studio)
