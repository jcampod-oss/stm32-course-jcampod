# CMakeLists.txt del examen final de Taller V (2026-S2)
# Un solo programa: ya no hay selector APP como en el proyecto de ejemplo.
# Si el enlazador dice "undefined reference to HAL_...", falta el .c de ese driver abajo.

# Set the minimum version of CMake that can be used
cmake_minimum_required(VERSION 3.20)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)
set(CMAKE_C_COMPILER_FORCED TRUE)
set(CMAKE_CXX_COMPILER_FORCED TRUE)

# Set target definition variables required by the toolchain file
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/target.cmake)

# Set the toolchain file for cross-compilation
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/gcc-arm-none-eabi.cmake)

# Project definition
project(examen-stm32)

# Enable CMake support for ASM and C/CPP languages
enable_language(C ASM)

set(PROJECT_NAME examen-stm32)
set(CMSIS_ROOT "$ENV{HOME}/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3")

# Create an executable object type
add_executable(${PROJECT_NAME})

# Include additional CMake files for flags, components, and files
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/flags.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/components.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/files.cmake)

# Archivos del proyecto (main.c, startup, syscall.c y sysmem.c ya estan en cmake/files.cmake)
target_sources(${PROJECT_NAME} PRIVATE
  ${CMAKE_SOURCE_DIR}/Core/Src/stm32f4xx_it.c
  ${CMAKE_SOURCE_DIR}/Core/Src/system_stm32f4xx.c
  ${CMAKE_SOURCE_DIR}/Core/Src/callbacks.c
  ${CMAKE_SOURCE_DIR}/Core/Src/system.c
  ${CMAKE_SOURCE_DIR}/Core/Src/mco.c
  ${CMAKE_SOURCE_DIR}/Core/Src/led_estado.c
  ${CMAKE_SOURCE_DIR}/Core/Src/refresco.c
  ${CMAKE_SOURCE_DIR}/Core/Src/uart.c
  ${CMAKE_SOURCE_DIR}/Core/Src/cmd_parser.c
  ${CMAKE_SOURCE_DIR}/Core/Src/commands.c
  ${CMAKE_SOURCE_DIR}/Core/Src/i2c_bus.c
  ${CMAKE_SOURCE_DIR}/Core/Src/ds1307.c
  ${CMAKE_SOURCE_DIR}/Core/Src/lcd.c
  ${CMAKE_SOURCE_DIR}/Core/Src/boton.c
  ${CMAKE_SOURCE_DIR}/Core/Src/adc.c
  ${CMAKE_SOURCE_DIR}/Core/Src/servo.c
)

# Drivers de la HAL, un archivo por linea (copiados de STM32Cube_FW_F4_V1.28.3)
target_sources(${PROJECT_NAME} PRIVATE
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_rcc_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_gpio.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_tim_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_dma_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_cortex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_flash.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_flash_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_pwr_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_uart.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_adc.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_adc_ex.c
  ${CMAKE_SOURCE_DIR}/Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal_i2c.c
)

# Add include directories
target_include_directories(${PROJECT_NAME} PRIVATE
  ${CMAKE_SOURCE_DIR}/Core/Inc                             # config.h, modulos y stm32f4xx_hal_conf.h
  ${CMSIS_ROOT}/Drivers/STM32F4xx_HAL_Driver/Inc           # HAL headers
  ${CMSIS_ROOT}/Drivers/CMSIS/Core/Include                 # core_cm4.h
  ${CMSIS_ROOT}/Drivers/CMSIS/Device/ST/STM32F4xx/Include  # stm32f4xx.h
)

# Compiler options
target_compile_options(${PROJECT_NAME} PRIVATE
  # User defined compiler options
)

# Add additional defined symbols
target_compile_definitions(${PROJECT_NAME} PRIVATE
  STM32F411xE
)

# Linker options
target_link_options(${PROJECT_NAME} PRIVATE
  # User defined linker options
)

# Muestra el tamano del programa al terminar de enlazar
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
  COMMAND ${CMAKE_SIZE} $<TARGET_FILE:${PROJECT_NAME}>
)
