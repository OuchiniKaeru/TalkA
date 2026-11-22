cmake_minimum_required(VERSION 3.20)
project(talka CXX C)
enable_language(RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

if(MSVC)
    add_compile_options(/W4 /utf-8)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup")
endif()

# The icon resource names the icon file and the header with its identifier, which are absolute paths of this build.
set(TALKA_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/talka.ico")
set(TALKA_RESOURCE_H "${CMAKE_CURRENT_SOURCE_DIR}/src/resource.h")
configure_file(assets/talka.rc.in "${CMAKE_CURRENT_BINARY_DIR}/talka.rc")

add_executable(talka
    src/main.cpp
    src/config.cpp
    src/fetch.cpp
    src/microphone.cpp
    src/models.cpp
    src/recognizer.cpp
    src/inject.cpp
    src/hotkey.cpp
    src/tray.cpp
    src/wav.cpp
    src/miniaudio.c
    "${CMAKE_CURRENT_BINARY_DIR}/talka.rc")
target_include_directories(talka PRIVATE src bin)
target_link_libraries(talka PRIVATE "${CMAKE_SOURCE_DIR}/bin/speech.lib" bcrypt)

# The engine's DLL belongs beside the executable, as a release of speech.cpp ships it.
add_custom_command(TARGET talka POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/bin/speech.dll" "$<TARGET_FILE_DIR:talka>")
