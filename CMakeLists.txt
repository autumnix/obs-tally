cmake_minimum_required(VERSION 3.22...3.30)

project(tally-obs VERSION 0.1.0 LANGUAGES C CXX)

set(PLUGIN_AUTHOR "Autumn Dawn")
set(PLUGIN_BUNDLE_ID "com.autumn.tally-obs")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ---------------------------------------------------------------------------
# Locate libobs / obs-frontend-api
# ---------------------------------------------------------------------------
# On macOS we link against the OBS app bundle's embedded frameworks.
# On Linux we use pkg-config. On Windows the user must point libobs_DIR /
# obs-frontend-api_DIR at an OBS dev build.
# ---------------------------------------------------------------------------

if(APPLE)
    if(NOT DEFINED OBS_APP_PATH)
        set(OBS_APP_PATH "/Applications/OBS.app" CACHE PATH "Path to OBS.app")
    endif()
    if(NOT EXISTS "${OBS_APP_PATH}")
        message(FATAL_ERROR "OBS.app not found at ${OBS_APP_PATH}. Set -DOBS_APP_PATH=...")
    endif()

    set(OBS_FRAMEWORKS_DIR "${OBS_APP_PATH}/Contents/Frameworks")
    set(OBS_PLUGINS_DIR    "${OBS_APP_PATH}/Contents/PlugIns")

    # The shipped OBS.app does not include public headers. Allow the user to
    # supply them from an obs-studio source checkout.
    if(NOT DEFINED OBS_INCLUDE_DIR)
        find_path(OBS_INCLUDE_DIR
            NAMES obs-module.h
            HINTS
                "${CMAKE_SOURCE_DIR}/external/obs-studio/libobs"
                "${CMAKE_SOURCE_DIR}/../obs-studio/libobs"
                /opt/homebrew/include/obs
                /usr/local/include/obs
        )
    endif()
    if(NOT OBS_INCLUDE_DIR)
        message(FATAL_ERROR
            "Could not find obs-module.h. Either:\n"
            "  1. Clone obs-studio next to this repo (../obs-studio), or\n"
            "  2. Set -DOBS_INCLUDE_DIR=/path/to/obs-studio/libobs")
    endif()

    if(NOT DEFINED OBS_FRONTEND_INCLUDE_DIR)
        find_path(OBS_FRONTEND_INCLUDE_DIR
            NAMES obs-frontend-api.h
            HINTS
                # OBS 31+: frontend/api/
                "${OBS_INCLUDE_DIR}/../frontend/api"
                "${CMAKE_SOURCE_DIR}/external/obs-studio/frontend/api"
                "${CMAKE_SOURCE_DIR}/../obs-studio/frontend/api"
                # OBS <=30: UI/obs-frontend-api/
                "${OBS_INCLUDE_DIR}/../UI/obs-frontend-api"
                "${CMAKE_SOURCE_DIR}/external/obs-studio/UI/obs-frontend-api"
                "${CMAKE_SOURCE_DIR}/../obs-studio/UI/obs-frontend-api"
        )
    endif()
    if(NOT OBS_FRONTEND_INCLUDE_DIR)
        message(FATAL_ERROR "Could not find obs-frontend-api.h")
    endif()

    # OBS source pulls SIMD intrinsics through `simde/`. Brew ships the headers.
    if(NOT DEFINED SIMDE_INCLUDE_DIR)
        find_path(SIMDE_INCLUDE_DIR
            NAMES simde/x86/sse2.h
            HINTS /opt/homebrew/include /usr/local/include
        )
    endif()
    if(NOT SIMDE_INCLUDE_DIR)
        message(FATAL_ERROR
            "Could not find simde headers. Install with: brew install simde")
    endif()

    # Resolve the frontend api dylib (name has varied across OBS releases).
    find_file(OBS_FRONTEND_API_LIB
        NAMES obs-frontend-api.dylib libobs-frontend-api.dylib
              libobs-frontend-api.1.dylib
        HINTS "${OBS_FRAMEWORKS_DIR}"
        NO_DEFAULT_PATH
    )
    if(NOT OBS_FRONTEND_API_LIB)
        message(FATAL_ERROR "Could not locate obs-frontend-api dylib in ${OBS_FRAMEWORKS_DIR}")
    endif()

    # OBS's libobs/obs-config.h includes obsconfig.h, which is normally
    # generated when building OBS itself. Plugins built against the OBS
    # source tree without building OBS need a stub.
    set(OBS_GENERATED_DIR "${CMAKE_BINARY_DIR}/obs-generated")
    file(MAKE_DIRECTORY "${OBS_GENERATED_DIR}")
    if(NOT EXISTS "${OBS_GENERATED_DIR}/obsconfig.h")
        file(WRITE "${OBS_GENERATED_DIR}/obsconfig.h"
            "#pragma once\n"
            "#define OBS_RELEASE_CANDIDATE 0\n"
            "#define OBS_BETA 0\n")
    endif()

    add_library(libobs SHARED IMPORTED)
    set_target_properties(libobs PROPERTIES
        IMPORTED_LOCATION "${OBS_FRAMEWORKS_DIR}/libobs.framework/libobs"
        INTERFACE_INCLUDE_DIRECTORIES "${OBS_INCLUDE_DIR};${SIMDE_INCLUDE_DIR};${OBS_GENERATED_DIR}"
    )

    add_library(obs-frontend-api SHARED IMPORTED)
    set_target_properties(obs-frontend-api PROPERTIES
        IMPORTED_LOCATION "${OBS_FRONTEND_API_LIB}"
        INTERFACE_INCLUDE_DIRECTORIES "${OBS_FRONTEND_INCLUDE_DIR}"
    )
elseif(UNIX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBOBS REQUIRED libobs)
    pkg_check_modules(OBS_FRONTEND REQUIRED obs-frontend-api)

    add_library(libobs INTERFACE)
    target_include_directories(libobs INTERFACE ${LIBOBS_INCLUDE_DIRS})
    target_link_libraries(libobs INTERFACE ${LIBOBS_LIBRARIES})

    add_library(obs-frontend-api INTERFACE)
    target_include_directories(obs-frontend-api INTERFACE ${OBS_FRONTEND_INCLUDE_DIRS})
    target_link_libraries(obs-frontend-api INTERFACE ${OBS_FRONTEND_LIBRARIES})
endif()

# ---------------------------------------------------------------------------
# Qt6
# ---------------------------------------------------------------------------
find_package(Qt6 REQUIRED COMPONENTS Core Widgets Gui)

# ---------------------------------------------------------------------------
# Plugin target
# ---------------------------------------------------------------------------
set(PLUGIN_SOURCES
    src/plugin-main.cpp
    src/tally-manager.cpp
    src/tally-projector.cpp
    src/tally-settings.cpp
    src/plugin-support.c
)

set(PLUGIN_HEADERS
    src/tally-manager.hpp
    src/tally-projector.hpp
    src/tally-settings.hpp
    src/plugin-support.h
)

add_library(${PROJECT_NAME} MODULE ${PLUGIN_SOURCES} ${PLUGIN_HEADERS})

target_include_directories(${PROJECT_NAME} PRIVATE src)

target_link_libraries(${PROJECT_NAME} PRIVATE
    libobs
    obs-frontend-api
    Qt6::Core
    Qt6::Widgets
    Qt6::Gui
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    PLUGIN_VERSION="${CMAKE_PROJECT_VERSION}"
)

# Match OBS's compiler flags so plugin ABI lines up.
if(APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        BUNDLE TRUE
        BUNDLE_EXTENSION "plugin"
        OUTPUT_NAME "tally-obs"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/cmake/macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_NAME "${PROJECT_NAME}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${PLUGIN_BUNDLE_ID}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${CMAKE_PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${CMAKE_PROJECT_VERSION}"
        XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/../../../Frameworks @loader_path/../../../Frameworks"
    )
    set_target_properties(${PROJECT_NAME} PROPERTIES
        INSTALL_RPATH "@executable_path/../Frameworks;@loader_path/../../../Frameworks"
        BUILD_WITH_INSTALL_RPATH TRUE
    )

    # Homebrew's Qt frameworks have absolute install names baked in. Rewrite
    # any LC_LOAD_DYLIB pointing at .../Qt*.framework/.../Qt* to @rpath so
    # the plugin uses OBS's bundled Qt at runtime instead of loading a
    # second Qt instance.
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND "${CMAKE_SOURCE_DIR}/cmake/macos/rewrite_qt_paths.sh"
                "$<TARGET_FILE:${PROJECT_NAME}>"
        COMMENT "Rewriting Qt load commands to @rpath"
        VERBATIM
    )
endif()

# ---------------------------------------------------------------------------
# Install / packaging
# ---------------------------------------------------------------------------
if(APPLE)
    set(USER_PLUGIN_DIR "$ENV{HOME}/Library/Application Support/obs-studio/plugins")

    install(TARGETS ${PROJECT_NAME}
        DESTINATION "${USER_PLUGIN_DIR}"
        BUNDLE DESTINATION "${USER_PLUGIN_DIR}"
    )

    install(DIRECTORY data/locale
        DESTINATION "${USER_PLUGIN_DIR}/${PROJECT_NAME}.plugin/Contents/Resources"
    )
endif()
