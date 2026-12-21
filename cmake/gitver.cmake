# Get author name
execute_process(
    COMMAND git log -1 --pretty=format:%an
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE AUTHOR
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE GIT_AUTHOR_RESULT
)

# Get current branch
execute_process(
    COMMAND git branch --show-current
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE BRANCH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE GIT_BRANCH_RESULT
)

# Get hash of the latest commit
execute_process(
    COMMAND git log --pretty=format:%h -n 1
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE GIT_HASH_RESULT
)

# Get last tag
execute_process(
    COMMAND git describe --tags --abbrev=0
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE LATEST_TAG
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE GIT_TAG_RESULT
)

# Get date of the latest commit
execute_process(
    COMMAND git log -1 --date=format:"%b %d %Y %H:%M:%S" --pretty=format:%cd
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    OUTPUT_VARIABLE DATE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE GIT_DATE_RESULT
)

# CMake keeps the quotes around the git date format, so git returns them as
# part of the output.  Strip them here; the header template adds its own.
string(REGEX REPLACE "^\"|\"$" "" DATE "${DATE}")

# Source trees exported without .git (CI VM syncs, release tarballs) have no
# git metadata.  Keep the build working and fall back to build-time values.
if(NOT GIT_AUTHOR_RESULT STREQUAL "0" OR AUTHOR STREQUAL "")
    set(AUTHOR "unknown")
endif()

if(NOT GIT_BRANCH_RESULT STREQUAL "0" OR BRANCH STREQUAL "")
    set(BRANCH "unknown")
endif()

if(NOT GIT_HASH_RESULT STREQUAL "0" OR HASH STREQUAL "")
    set(HASH "unknown")
endif()

if(NOT GIT_TAG_RESULT STREQUAL "0" OR LATEST_TAG STREQUAL "")
    set(LATEST_TAG "unknown")
endif()

if(NOT GIT_DATE_RESULT STREQUAL "0" OR DATE STREQUAL "")
    string(TIMESTAMP DATE "%b %d %Y %H:%M:%S")
endif()

# Define a variable for CI_BUILD
set(CI_BUILD 0)

# Create git_version.h file
configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/git_version.h.in
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/git_version.h
)
