cmake_minimum_required(VERSION 3.16)
project(CardDuel LANGUAGES CXX)

# MSVC 按 UTF-8 读取源码并生成字符串，保留游戏里的中文。
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Threads REQUIRED)
add_library(card_duel_core Game.cpp Participant.cpp Shotgun.cpp RoundRules.cpp)
target_compile_features(card_duel_core PUBLIC cxx_std_17)

add_executable(card_duel_cli main.cpp)
target_link_libraries(card_duel_cli PRIVATE card_duel_core Threads::Threads)

option(BUILD_QT_GAME "Build the Qt Widgets game" ON)
if(BUILD_QT_GAME)
    find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia)
    # V10 图集较大，用 rcc 两阶段生成对象文件，避免编译超大的 C++ 字节数组。
    qt6_add_big_resources(table_resources TableV10/table_v10.qrc FlipCounter/flipcounter.qrc
                          assets/audio/audio.qrc OPTIONS -no-compress)
    add_executable(card_duel_qt QtMain.cpp SaveManager.cpp TableWidget.cpp GameAudio.cpp ${table_resources})
    # Windows 图形版不附带黑色控制台；终端版仍保留控制台。
    set_target_properties(card_duel_qt PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(card_duel_qt PRIVATE card_duel_core Qt6::Widgets Qt6::Multimedia)
endif()

