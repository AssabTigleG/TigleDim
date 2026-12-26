cmake_minimum_required(VERSION 3.20)
project(TigleDim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DUNICODE -D_UNICODE)

set(SOURCES
    src/main.cpp
    src/monitors.cpp
    src/flyout.cpp
    src/config.cpp
    src/tray.cpp
    src/location.cpp
    src/crt_stubs.cpp
    src/resource.rc
)

add_executable(TigleDim WIN32 ${SOURCES})

target_link_libraries(TigleDim PRIVATE
    kernel32
    user32
    gdi32
    dxva2
    shell32
    advapi32
)

if(MSVC)
    set_source_files_properties(src/crt_stubs.cpp PROPERTIES COMPILE_FLAGS "/GL-")
    target_compile_options(TigleDim PRIVATE /O1 /Oi /GS- /Gs65536 /GR- /GL /Gy /W4 /permissive- /utf-8)
    set_target_properties(TigleDim PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS /NODEFAULTLIB /ENTRY:wWinMainCRTStartup /LTCG /OPT:REF /OPT:ICF"
    )
endif()
