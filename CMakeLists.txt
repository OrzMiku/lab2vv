cmake_minimum_required(VERSION 3.30)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(SOURCE_SET
    src/main.c
)

project(l2vv C)

add_executable(${PROJECT_NAME} ${SOURCE_SET})

set_target_properties(${PROJECT_NAME} PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_include_directories(${PROJECT_NAME} PRIVATE
    include
)

if(UNIX)
    target_link_libraries(${PROJECT_NAME} PRIVATE m)
endif()
