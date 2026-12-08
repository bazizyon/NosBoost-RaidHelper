cmake_minimum_required(VERSION 4.1)
project(RaidHelper)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
        nosboost_sdk
        GIT_REPOSITORY https://github.com/halilefe4228/NosSDK_-NosBoost-.git
        GIT_TAG main
)
FetchContent_MakeAvailable(nosboost_sdk)

FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG 691b89baae95d56df42a59b031c9d19685b7ab2f
)
FetchContent_MakeAvailable(imgui)

add_library(RaidHelper SHARED
        RaidHelper/RaidHelper.cpp
        RaidHelper/Memory.cpp
        RaidHelper/GroundEffects.cpp
        RaidHelper/EffectCatalog.cpp
        RaidHelper/MapImage.cpp
        RaidHelper/MapOverlay.cpp
        RaidHelper/MapKey.cpp
        RaidHelper/BossGauge.cpp
        RaidHelper/ArrowMarks.cpp
        RaidHelper/PickupRange.cpp
        RaidHelper/GameCall.cpp
        RaidHelper/GameHint.cpp
        RaidHelper/ItemCatalog.cpp
        RaidHelper/Raids/Raids.cpp
        RaidHelper/Raids/Glacerus.cpp
        RaidHelper/Raids/Kertos.cpp
        RaidHelper/Raids/Mechanics.cpp
        RaidHelper/Raids/FrozenNames.cpp
        RaidHelper/Raids/ZoneWarning.cpp
        RaidHelper/resources.rc
        WidgetKit/WidgetKit.cpp
        WidgetKit/Dropdown.cpp
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
)

target_include_directories(RaidHelper PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        ${CMAKE_CURRENT_SOURCE_DIR}/WidgetKit
        ${CMAKE_CURRENT_SOURCE_DIR}/RaidHelper
        ${nosboost_sdk_SOURCE_DIR}/classes
        ${nosboost_sdk_SOURCE_DIR}/classes/enums
        ${nosboost_sdk_SOURCE_DIR}/classes/structs
        ${nosboost_sdk_SOURCE_DIR}/packets
        ${nosboost_sdk_SOURCE_DIR}/packets/sub
        ${imgui_SOURCE_DIR}
)

target_compile_options(RaidHelper PRIVATE /EHsc /MP /Z7)
target_link_options(RaidHelper PRIVATE /DEBUG /OPT:REF /OPT:ICF)

if(NOT DEFINED ENV{CI})
    set_target_properties(RaidHelper PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "C:/Program Files (x86)/Nostale/mods"
    )
endif()
