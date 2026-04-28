cmake_minimum_required(VERSION 3.16)

project(linux_vping_module C)

set(MODULE_NAME vping)
find_program(MAKE_EXECUTABLE make REQUIRED)
find_program(BASH_EXECUTABLE bash REQUIRED)

execute_process(
    COMMAND uname -r
    OUTPUT_VARIABLE KERNEL_RELEASE
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

set(KERNEL_BUILD_DIR "/lib/modules/${KERNEL_RELEASE}/build")
set(MODULE_KO "${CMAKE_CURRENT_SOURCE_DIR}/${MODULE_NAME}.ko")

if(NOT EXISTS "${KERNEL_BUILD_DIR}")
    message(WARNING "Kernel headers not found: ${KERNEL_BUILD_DIR}")
endif()

add_custom_target(${MODULE_NAME}_module ALL
    COMMAND ${MAKE_EXECUTABLE} -C "${KERNEL_BUILD_DIR}" M="${CMAKE_CURRENT_SOURCE_DIR}" modules
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building Linux kernel module via Kbuild"
)

add_custom_target(clean-module
    COMMAND ${MAKE_EXECUTABLE} -C "${KERNEL_BUILD_DIR}" M="${CMAKE_CURRENT_SOURCE_DIR}" clean
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Cleaning Linux kernel module artifacts"
)

add_custom_target(test-module
    COMMAND ${BASH_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tests/smoke_test.sh" "${MODULE_KO}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    DEPENDS ${MODULE_NAME}_module
    COMMENT "Running smoke test for Linux kernel module"
)
