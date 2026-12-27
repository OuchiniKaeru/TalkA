cmake_minimum_required(VERSION 3.20)
project(talka CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

if(WIN32)
    enable_language(RC)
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
        src/dictionary.cpp
        src/fetch_win.cpp
        src/microphone.cpp
        src/models.cpp
        src/overlay_win.cpp
        src/progress_win.cpp
        src/recognizer.cpp
        src/inject_win.cpp
        src/hotkey_win.cpp
        src/tray_win.cpp
        src/wav.cpp
        src/miniaudio.c
        src/platform_win.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/talka.rc")
    target_include_directories(talka PRIVATE src bin)
    target_link_libraries(talka PRIVATE "${CMAKE_SOURCE_DIR}/bin/speech.lib" bcrypt gdiplus)

    # The engine's DLLs belong beside the executable, as a release of speech.cpp ships them.
    file(GLOB TALKA_ENGINE_DLLS CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/bin/*.dll")
    add_custom_command(TARGET talka POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TALKA_ENGINE_DLLS} "$<TARGET_FILE_DIR:talka>")
else()
    # The engine's shared library, the X server for the key and the typing, and GLib's session bus for the tray.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ENGINE REQUIRED openssl)
    pkg_check_modules(X11 REQUIRED x11 xtst xi xrandr xext)
    pkg_check_modules(GIO REQUIRED gio-2.0)
    pkg_check_modules(GDKPIXBUF REQUIRED gdk-pixbuf-2.0)
    find_package(Threads REQUIRED)

    add_executable(talka
        src/main.cpp
        src/config.cpp
        src/dictionary.cpp
        src/fetch_linux.cpp
        src/microphone.cpp
        src/models.cpp
        src/overlay_linux.cpp
        src/progress.cpp
        src/recognizer.cpp
        src/inject_linux.cpp
        src/hotkey_linux.cpp
        src/tray_linux.cpp
        src/wav.cpp
        src/miniaudio.c
        src/platform_linux.cpp)
    target_include_directories(talka PRIVATE src bin ${ENGINE_INCLUDE_DIRS} ${X11_INCLUDE_DIRS} ${GIO_INCLUDE_DIRS} ${GDKPIXBUF_INCLUDE_DIRS})
    target_link_libraries(talka PRIVATE
        "${CMAKE_SOURCE_DIR}/bin/libspeech.so"
        ${ENGINE_LIBRARIES} ${X11_LIBRARIES} ${GIO_LIBRARIES} ${GDKPIXBUF_LIBRARIES}
        Threads::Threads ${CMAKE_DL_LIBS} m)
    # The library is copied beside the executable, and the executable looks for it there.
    set_target_properties(talka PROPERTIES BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN:$ORIGIN/../lib")
    add_custom_command(TARGET talka POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/bin/libspeech.so.4" "$<TARGET_FILE_DIR:talka>")

    # The launcher and the icon, so a desktop shows the app's own icon and name. The launcher names this
    # build's executable, which finds its config and models beside itself.
    set(TALKA_EXECUTABLE "${CMAKE_CURRENT_BINARY_DIR}/talka")
    configure_file(assets/talka.desktop.in "${CMAKE_CURRENT_BINARY_DIR}/talka.desktop")
    install(TARGETS talka RUNTIME DESTINATION bin)
    install(FILES "${CMAKE_SOURCE_DIR}/bin/libspeech.so.4" DESTINATION lib)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/talka.desktop" DESTINATION share/applications)
    install(FILES assets/TalkA.png DESTINATION share/icons/hicolor/256x256/apps RENAME talka.png)
endif()

# The dictionary's own check: a CSV in, a text out, and what does not hold said on the exit code.
add_executable(talka_dictionary_check checks/dictionary_check.cpp src/dictionary.cpp)
target_include_directories(talka_dictionary_check PRIVATE src)
if(MSVC)
    # The Windows branch above made every executable a GUI one, which would hide this check's report.
    target_link_options(talka_dictionary_check PRIVATE /SUBSYSTEM:CONSOLE /ENTRY:mainCRTStartup)
endif()

# The config's own check: the keys it reads and what a missing one leaves behind.
add_executable(talka_config_check checks/config_check.cpp src/config.cpp)
target_include_directories(talka_config_check PRIVATE src)
if(MSVC)
    target_link_options(talka_config_check PRIVATE /SUBSYSTEM:CONSOLE /ENTRY:mainCRTStartup)
endif()

# The progress a line of the download log says, and the question a desktop start asks, both for Linux's zenity box.
if(UNIX AND NOT APPLE)
    add_executable(talka_progress_check checks/progress_check.cpp src/progress.cpp)
    target_include_directories(talka_progress_check PRIVATE src)

    add_executable(talka_ask_check checks/ask_check.cpp src/platform_linux.cpp src/progress.cpp)
    target_include_directories(talka_ask_check PRIVATE src ${X11_INCLUDE_DIRS})
    target_link_libraries(talka_ask_check PRIVATE ${X11_LIBRARIES})
endif()
