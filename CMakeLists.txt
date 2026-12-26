cmake_minimum_required(VERSION 3.20)
project(EinsteinDiceChess LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()

include(cmake/CoreSources.cmake)
add_library(einstein_core STATIC ${EINSTEIN_CORE_SOURCES})
target_compile_features(einstein_core PUBLIC cxx_std_17)
target_include_directories(einstein_core PUBLIC src)

add_library(einstein_game STATIC
    src/app/Game.h
    src/app/Game.cpp
    src/app/Save.h
    src/app/Save.cpp
)
target_link_libraries(einstein_game PUBLIC einstein_core)

add_executable(einstein_cli src/cli/main.cpp src/cli/Cli.h src/cli/Cli.cpp)
target_link_libraries(einstein_cli PRIVATE einstein_game)
if(MINGW)
    target_link_options(einstein_cli PRIVATE -static)
endif()

option(EINSTEIN_BUILD_GUI "Build the desktop game when Qt 6 Widgets is available" ON)
if(EINSTEIN_BUILD_GUI)
    find_package(Qt6 6.2 COMPONENTS Widgets QUIET)
    if(TARGET Qt6::Widgets)
        add_library(einstein_ui STATIC
            src/gui/Art.h src/gui/Art.cpp src/gui/Materials.cpp
            src/gui/Gui.h src/gui/Gui.cpp src/gui/Screens.cpp)
        target_link_libraries(einstein_ui PUBLIC einstein_game Qt6::Widgets)
        add_executable(einstein_gui WIN32 src/gui/main.cpp)
        target_link_libraries(einstein_gui PRIVATE einstein_ui)
        if(WIN32)
            enable_language(RC)
            if(MINGW)
                # windres 在含有非 ASCII 字符的绝对路径下可能无法调用预处理器。
                configure_file(src/gui/EinStein.ico EinStein.ico COPYONLY)
                configure_file(src/gui/Icon.rc Icon.rc COPYONLY)
                add_custom_command(OUTPUT icon.obj
                    COMMAND "${CMAKE_RC_COMPILER}" --use-temp-file -O coff Icon.rc icon.obj
                    DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/Icon.rc"
                            "${CMAKE_CURRENT_BINARY_DIR}/EinStein.ico" VERBATIM)
                target_sources(einstein_gui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/icon.obj")
            else()
                target_sources(einstein_gui PRIVATE src/gui/Icon.rc)
                target_include_directories(einstein_gui PRIVATE src/gui)
            endif()
        endif()
        # 仅在图标设计改变时手动运行，普通构建直接使用库内的图标。
        add_executable(icon_generator EXCLUDE_FROM_ALL src/gui/IconGenerator.cpp src/gui/Art.cpp)
        target_link_libraries(icon_generator PRIVATE Qt6::Widgets einstein_core)
    else()
        message(STATUS "Qt 6 Widgets not found. Skipping einstein_gui.")
    endif()
endif()

add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EinsteinBot.cpp"
    COMMAND "${CMAKE_COMMAND}" "-DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/EinsteinBot.cpp"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CombineBot.cmake"
    DEPENDS cmake/CombineBot.cmake cmake/CoreSources.cmake src/bot/main.cpp ${EINSTEIN_CORE_SOURCES}
    VERBATIM
)
add_custom_target(bot_submission DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/EinsteinBot.cpp")

# JsonCpp 只用于 Botzone。未安装时仍能构建本地对局、测试和单文件提交源码。
option(EINSTEIN_BUILD_BOT "Build the Botzone executable if JsonCpp is installed" ON)
if(EINSTEIN_BUILD_BOT)
    find_package(jsoncpp CONFIG QUIET)
    if(TARGET JsonCpp::JsonCpp)
        add_executable(einstein_bot src/bot/main.cpp)
        target_link_libraries(einstein_bot PRIVATE einstein_core JsonCpp::JsonCpp)
        add_dependencies(einstein_bot bot_submission)
    else()
        message(STATUS "JsonCpp not found. Skipping einstein_bot; bot_submission is available.")
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(einstein_tests tests/test_main.cpp src/cli/Cli.cpp)
    target_link_libraries(einstein_tests PRIVATE einstein_game)
    add_test(NAME core.types COMMAND einstein_tests types)
    add_test(NAME core.rules COMMAND einstein_tests rules)
    add_test(NAME core.ai COMMAND einstein_tests ai)
    add_test(NAME app.game COMMAND einstein_tests game)
    add_test(NAME app.save COMMAND einstein_tests save)
    add_test(NAME cli.interaction COMMAND einstein_tests cli)
    if(TARGET einstein_ui)
        find_package(Qt6 COMPONENTS Test QUIET)
        if(TARGET Qt6::Test)
            add_executable(gui_tests tests/test_gui.cpp src/cli/Cli.cpp)
            target_link_libraries(gui_tests PRIVATE einstein_ui Qt6::Test)
            add_test(NAME gui.interaction COMMAND gui_tests -platform offscreen)
        endif()
    endif()
    if(TARGET einstein_bot)
        add_test(NAME bot.protocol COMMAND "${CMAKE_COMMAND}"
            "-DBOT=$<TARGET_FILE:einstein_bot>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_bot.cmake")
    endif()
endif()
