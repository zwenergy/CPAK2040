cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)

set(PICO_PLATFORM rp2040)
set(PICO_BOARD pico CACHE STRING "Original Pico")

include(pico_sdk_import.cmake)

set(PROJECT CPAK2040-40-standalone-dev)

project(${PROJECT})

pico_sdk_init()

add_compile_options( -Ofast -Wall )

if(NOT PICO_BOARD STREQUAL "pico")
    message(FATAL_ERROR "Only the original pico is supported")
endif()
add_executable(${PROJECT} pak.c session.c volume.c)
pico_set_binary_type(${PROJECT} copy_to_ram)

pico_enable_stdio_usb(${PROJECT} 0)
pico_enable_stdio_uart(${PROJECT} 1)

pico_add_extra_outputs(${PROJECT})

target_sources(${PROJECT} PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/main.c
                                 ${CMAKE_CURRENT_SOURCE_DIR}/usb_descriptors.c
                                 ${CMAKE_CURRENT_SOURCE_DIR}/msc_disk.c)

# Make sure TinyUSB can find tusb_config.h
target_include_directories(${PROJECT} PUBLIC
                           ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(${PROJECT} pico_stdlib pico_multicore hardware_flash tinyusb_device tinyusb_board)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set_property(TARGET ${PROJECT} APPEND PROPERTY LINK_DEPENDS
             ${CMAKE_CURRENT_SOURCE_DIR}/check_image.py)
add_custom_command(TARGET ${PROJECT} POST_BUILD
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_image.py
            $<TARGET_FILE:${PROJECT}> ${CMAKE_CURRENT_BINARY_DIR}/${PROJECT}.uf2
    VERBATIM)
