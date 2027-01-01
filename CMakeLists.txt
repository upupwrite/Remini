cmake_minimum_required(VERSION 3.19)

project(
  Remini
  VERSION 0.1
  LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets Gui)

# The global-hotkey implementation uses X11 only on desktop Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  find_package(X11 REQUIRED)
endif()

set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/app)
set(MARKDOWN_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/markdown)
set(NAVIGATION_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/navigation)
set(SEARCH_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/search)
set(SETTINGS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/settings)
set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/platform)
set(WIDGETS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/widgets)

# Set this before targets are created; CMake copies it into each target's
# AUTOUIC_SEARCH_PATHS property when the target is initialized.
set(CMAKE_AUTOUIC_SEARCH_PATHS ${APP_DIR} ${SETTINGS_DIR})

# ---------------------------------------------------------------------------
# Markdown parser core.
#
# These translation units are needed by the application, the Catch2 tests and
# the standalone benchmark. Building them in a shared OBJECT library means the
# compiler only sees each source once per build tree instead of once per target.
# ---------------------------------------------------------------------------
set(REMINI_PARSER_SOURCES
    ${MARKDOWN_DIR}/parsing/markdownparser.cpp
    ${MARKDOWN_DIR}/parsing/markdownparser.h
    ${MARKDOWN_DIR}/parsing/markdownparserbackend.cpp
    ${MARKDOWN_DIR}/parsing/markdownparserbackend.h
    ${MARKDOWN_DIR}/parsing/md4cmarkdownparserbackend.cpp
    ${MARKDOWN_DIR}/parsing/md4cmarkdownparserbackend.h
    ${MARKDOWN_DIR}/parsing/tablesourcemapper.cpp
    ${MARKDOWN_DIR}/parsing/tablesourcemapper.h
    ${MARKDOWN_DIR}/parsing/blockstructure.cpp
    ${MARKDOWN_DIR}/parsing/blockstructure.h
    ${MARKDOWN_DIR}/tables/markdowntablemodel.cpp
    ${MARKDOWN_DIR}/tables/markdowntablemodel.h
    ${MARKDOWN_DIR}/tables/markdowntableinteraction.cpp
    ${MARKDOWN_DIR}/tables/markdowntableinteraction.h
    ${MARKDOWN_DIR}/tables/markdowntablelayout.cpp
    ${MARKDOWN_DIR}/tables/markdowntablelayout.h
    ${MARKDOWN_DIR}/tables/markdowntableserializer.cpp
    ${MARKDOWN_DIR}/tables/markdowntableserializer.h
    ${MARKDOWN_DIR}/parsing/formatdata.cpp
    ${MARKDOWN_DIR}/parsing/formatdata.h
    ${MARKDOWN_DIR}/blockdata.cpp
    ${MARKDOWN_DIR}/blockdata.h
    ${MARKDOWN_DIR}/blocksupport.h
    ${MARKDOWN_DIR}/linedata.cpp
    ${MARKDOWN_DIR}/linedata.h)

add_library(ReminiMarkdownObjects OBJECT ${REMINI_PARSER_SOURCES})

target_include_directories(
  ReminiMarkdownObjects PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${MARKDOWN_DIR})

target_link_libraries(ReminiMarkdownObjects PUBLIC Qt${QT_VERSION_MAJOR}::Gui)

target_compile_features(ReminiMarkdownObjects PUBLIC cxx_std_17)

# Prefer a recent installed MD4C package. Older distro releases have known
# CommonMark/GFM parsing bugs fixed upstream, so require at least 0.5.0.
# Fetching is explicit to keep ordinary and offline builds dependency-free.
option(REMINI_ENABLE_MD4C "Enable the MD4C Markdown parser backend" ON)
option(REMINI_FETCH_MD4C "Fetch pinned MD4C v0.6.0 when no suitable package is installed" OFF)
if(REMINI_ENABLE_MD4C)
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(REMINI_MD4C QUIET IMPORTED_TARGET md4c>=0.5.0)
  endif()

  if(TARGET PkgConfig::REMINI_MD4C)
    target_link_libraries(ReminiMarkdownObjects PUBLIC PkgConfig::REMINI_MD4C)
    target_compile_definitions(ReminiMarkdownObjects PUBLIC REMINI_HAS_MD4C=1)
    message(STATUS "MD4C backend enabled from system package")
  elseif(REMINI_FETCH_MD4C)
    enable_language(C)
    include(FetchContent)
    set(BUILD_HTML_LIBRARY OFF CACHE BOOL "" FORCE)
    set(BUILD_MD2HTML_EXECUTABLE OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(md4c
      GIT_REPOSITORY https://github.com/mity/md4c.git
      GIT_TAG v0.6.0
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(md4c)
    target_link_libraries(ReminiMarkdownObjects PUBLIC md4c)
    target_compile_definitions(ReminiMarkdownObjects PUBLIC REMINI_HAS_MD4C=1)
    message(STATUS "MD4C backend enabled from pinned upstream v0.6.0")
  else()
    message(STATUS "MD4C >= 0.5.0 not found; using native backend (or enable REMINI_FETCH_MD4C)")
  endif()
endif()

set_target_properties(ReminiMarkdownObjects PROPERTIES POSITION_INDEPENDENT_CODE
                                                       ON)

# ---------------------------------------------------------------------------
# Application core.
#
# Everything except main.cpp lives here. The Remini executable and CatchTests
# both link these objects, so application sources are not compiled twice.
# ---------------------------------------------------------------------------
set(REMINI_CORE_SOURCES
    ${APP_DIR}/mainwindow.cpp
    ${APP_DIR}/mainwindow.h
    ${APP_DIR}/mainwindow.ui
    ${APP_DIR}/views_handler.cpp
    ${APP_DIR}/views_handler.h
    ${APP_DIR}/appeventfilter.cpp
    ${APP_DIR}/appeventfilter.h
    ${APP_DIR}/startuptext.h
    ${APP_DIR}/theme.h
    ${MARKDOWN_DIR}/mkedit.cpp
    ${MARKDOWN_DIR}/tables/markdowntablerenderer.cpp
    ${MARKDOWN_DIR}/tables/markdowntablerenderer.h
    ${MARKDOWN_DIR}/mkedit.h
    ${MARKDOWN_DIR}/highlighter.cpp
    ${MARKDOWN_DIR}/highlighter.h
    ${MARKDOWN_DIR}/markdownconnections.cpp
    ${MARKDOWN_DIR}/markdownconnections.h
    ${MARKDOWN_DIR}/rendering/markdownrenderer.cpp
    ${MARKDOWN_DIR}/rendering/markdownrenderer.h
    ${MARKDOWN_DIR}/mktextdocument.cpp
    ${MARKDOWN_DIR}/mktextdocument.h
    ${MARKDOWN_DIR}/editcommand.cpp
    ${MARKDOWN_DIR}/editcommand.h
    ${MARKDOWN_DIR}/tabledata.cpp
    ${MARKDOWN_DIR}/tabledata.h
    ${NAVIGATION_DIR}/navigationmodel.cpp
    ${NAVIGATION_DIR}/navigationmodel.h
    ${NAVIGATION_DIR}/navigationview.cpp
    ${NAVIGATION_DIR}/navigationview.h
    ${SEARCH_DIR}/textsearchworker.cpp
    ${SEARCH_DIR}/textsearchworker.h
    ${SETTINGS_DIR}/settingsdialog.cpp
    ${SETTINGS_DIR}/settingsdialog.h
    ${SETTINGS_DIR}/settingskeys.h
    ${SETTINGS_DIR}/settingsdialog.ui
    ${WIDGETS_DIR}/recentfilesdialog.cpp
    ${WIDGETS_DIR}/recentfilesdialog.h
    ${WIDGETS_DIR}/togglebutton.cpp
    ${WIDGETS_DIR}/togglebutton.h
    ${PLATFORM_DIR}/windowapi.cpp
    ${PLATFORM_DIR}/windowapi.h
    resources/icons.qrc)

if(WIN32)
  list(APPEND REMINI_CORE_SOURCES ${PLATFORM_DIR}/iwindowapi.h)
endif()

add_library(ReminiCoreObjects OBJECT ${REMINI_CORE_SOURCES})

# Include the src root to preserve existing module-qualified includes such as
# "settings/settingsdialog.h", plus each module for concise local includes.
target_include_directories(
  ReminiCoreObjects
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src
         ${APP_DIR}
         ${MARKDOWN_DIR}
         ${NAVIGATION_DIR}
         ${SEARCH_DIR}
         ${SETTINGS_DIR}
         ${PLATFORM_DIR}
         ${WIDGETS_DIR})

target_link_libraries(ReminiCoreObjects PUBLIC Qt${QT_VERSION_MAJOR}::Widgets)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(ReminiCoreObjects PUBLIC X11::X11)
endif()

set_target_properties(ReminiMarkdownObjects ReminiCoreObjects PROPERTIES
    AUTOMOC_UNITY_BUILD OFF
    OPTIMIZE_DEPENDENCIES ON
)

set_target_properties(ReminiCoreObjects PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ---------------------------------------------------------------------------
# Main executable. Only main.cpp is compiled here; everything else is reused
# from the object libraries above.
# ---------------------------------------------------------------------------
if(QT_VERSION_MAJOR GREATER_EQUAL 6)
  qt_add_executable(Remini MANUAL_FINALIZATION ${APP_DIR}/main.cpp)
elseif(ANDROID)
  add_library(Remini SHARED ${APP_DIR}/main.cpp)
else()
  add_executable(Remini ${APP_DIR}/main.cpp)
endif()

target_link_libraries(Remini PRIVATE ReminiCoreObjects ReminiMarkdownObjects)


# Tests are opt-in so normal builds do not require Catch2 or compile any test
# targets (including MarkdownParsingTests). Define BUILD_TESTING before
# include(CTest) so the standard CTest option defaults to OFF.
option(BUILD_TESTING "Build the test suites (MarkdownParsingTests and CatchTests)"
       OFF)
include(CTest)

if(BUILD_TESTING)
    add_subdirectory(CatchTests)
    add_test(NAME MarkdownParsingTests COMMAND MarkdownParsingTests)
    add_test(NAME CatchTests COMMAND CatchTests)
endif()

# The standalone parser benchmark is opt-in and does not affect normal builds.
option(REMINI_BUILD_BENCHMARKS "Build Markdown parser performance benchmarks"
       OFF)
if(REMINI_BUILD_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

set_target_properties(
  Remini
  PROPERTIES MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
             MACOSX_BUNDLE_SHORT_VERSION_STRING
             ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
             MACOSX_BUNDLE TRUE
             WIN32_EXECUTABLE TRUE)

if(QT_VERSION_MAJOR EQUAL 6)
  qt_finalize_executable(Remini)
endif()
