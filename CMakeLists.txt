cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME BSV2026)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user sources here
    Core/Src/eeprom.c
    Core/Src/segment.c
    Core/Src/imu.c
    Core/Src/battery.c
    Core/Src/lv_port_disp.c
    Core/Src/console.c
    Core/Src/sao.c
    Core/Src/environ.c
    Core/Src/led.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined include paths
    Drivers/ST7789
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx
    # Add user defined libraries
)

# Enable float formatting
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE "LINKER:-u,_printf_float")

# LVGL
set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/Core/Inc/lv_conf.h CACHE PATH "LVGL config")
set(LVGL_DIR Drivers/lvgl)
option(CONFIG_LV_USE_THORVG_INTERNAL OFF)
option(CONFIG_LV_BUILD_EXAMPLES OFF)
option(CONFIG_LV_BUILD_DEMOS OFF)
add_subdirectory(${LVGL_DIR})
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    Core/Src/fonts/dos_vga_16.c
    Core/Src/img/sponsor1.c
    Core/Src/img/sponsor2.c
    Core/Src/img/sponsor3.c
    Core/Src/img/masks.c
)
target_link_libraries(${CMAKE_PROJECT_NAME} lvgl)

set(WITH_SAO_SETUP OFF)
if(WITH_SAO_SETUP)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE Core/Src/sao_setup.c)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE SAO_SETUP=1)
endif()