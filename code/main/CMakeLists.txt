# This file was automatically generated for projects
# without default 'CMakeLists.txt' file.

##################################################################
##################################################################
# ESP-IDF first reads every component CMakeLists.txt in CMake script mode to collect the
# requirements (CMAKE_BUILD_EARLY_EXPANSION). There the current directory is not the project,
# so CMAKE_CURRENT_SOURCE_DIR / CMAKE_SOURCE_DIR must not be used: a recursive glob of it
# scanned the whole runner file system and CMake ran out of memory (GitHub Actions, exit 143).
# The version file is only generated in the real configure run.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
execute_process(COMMAND git log --pretty=format:'%h' -n 1
                WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
                OUTPUT_VARIABLE GIT_REV
                ERROR_QUIET)

string(TIMESTAMP BUILD_TIME "%Y-%m-%d %H:%M")

# Check whether we got any revision (which isn't
# always the case, e.g. when someone downloaded a zip
# file from Github instead of a checkout)
if ("${GIT_REV}" STREQUAL "")
    set(GIT_REV "N/A")
    set(GIT_DIFF "")
    set(GIT_TAG "N/A")
    set(GIT_BRANCH "N/A")
else()
    execute_process(
        COMMAND bash -c "git diff --quiet --exit-code || echo +"
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
        OUTPUT_VARIABLE GIT_DIFF)
    execute_process(
        COMMAND git describe --exact-match --tags
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
        OUTPUT_VARIABLE GIT_TAG ERROR_QUIET)
    execute_process(
        COMMAND git rev-parse --abbrev-ref HEAD
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}
        OUTPUT_VARIABLE GIT_BRANCH)

    string(STRIP "${GIT_REV}" GIT_REV)
    string(SUBSTRING "${GIT_REV}" 1 7 GIT_REV)
    string(STRIP "${GIT_DIFF}" GIT_DIFF)
    string(STRIP "${GIT_TAG}" GIT_TAG)
    string(STRIP "${GIT_BRANCH}" GIT_BRANCH)
endif()

set(VERSION "const char* GIT_REV=\"${GIT_REV}${GIT_DIFF}\";
const char* GIT_TAG=\"${GIT_TAG}\";
const char* GIT_BRANCH=\"${GIT_BRANCH}\";
const char* BUILD_TIME=\"${BUILD_TIME}\";")

if ("${GIT_TAG}" STREQUAL "") # Tag not set, show branch
    set(VERSION_HTML "Development-Branch: ${GIT_BRANCH} (Commit: ${GIT_REV}${GIT_DIFF})\n${GIT_REV}")
else() # Tag is set, ignore branch
    set(VERSION_HTML "Release: ${GIT_TAG} (Commit: ${GIT_REV}${GIT_DIFF})\n${GIT_REV}")
endif()

if(EXISTS ${CMAKE_CURRENT_LIST_DIR}/version.cpp)
    file(READ ${CMAKE_CURRENT_LIST_DIR}/version.cpp VERSION_)
else()
    set(VERSION_ "")
endif()

if ((NOT "${VERSION}" STREQUAL "${VERSION_}") OR (NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/../../sd-card/html/version.txt))
    file(WRITE ${CMAKE_CURRENT_LIST_DIR}/version.cpp "${VERSION}")
    # repository root/sd-card/html/version.txt, the Web UI version the firmware checks at boot
    file(WRITE ${CMAKE_CURRENT_LIST_DIR}/../../sd-card/html/version.txt "${VERSION_HTML}")
endif()
endif() # NOT CMAKE_BUILD_EARLY_EXPANSION
#######################################################################
#######################################################################


FILE(GLOB_RECURSE app_sources ${CMAKE_CURRENT_LIST_DIR}/*.*)

# idf_component_register(SRCS ${app_sources})

idf_component_register(SRCS ${app_sources}
                    INCLUDE_DIRS "."
                    REQUIRES esp_psram)