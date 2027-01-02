find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

# ---------------------------------------------------------------------------
# Catch2 v3 dependency.
#
# Prefer a pre-installed Catch2 v3 package. CI installs the pinned Windows
# build into a cacheable prefix, while Linux uses the distribution package.
# If no package is available, fetch a pinned release so a fresh developer
# checkout can still configure without manual dependency setup.
#
# Note: find_package() is intentionally NOT REQUIRED here, so that the fallback
# below can run. A missing Catch2 that cannot be downloaded still fails loudly
# through FetchContent.
# ---------------------------------------------------------------------------
set(REMINI_CATCH2_TAG v3.7.1)

find_package(Catch2 3 QUIET)

if(NOT Catch2_FOUND)
    message(STATUS "Catch2 v3 not found; fetching ${REMINI_CATCH2_TAG}")

    include(FetchContent)

    # Keep Catch2's own tests, docs, and extras out of the build.
    set(CATCH_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
    set(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)
    set(CATCH_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG ${REMINI_CATCH2_TAG}
        GIT_SHALLOW TRUE
        GIT_PROGRESS TRUE
    )
    FetchContent_MakeAvailable(Catch2)
else()
    message(STATUS "Using installed Catch2 ${Catch2_VERSION}")
endif()

# The Markdown parsing module is text-only and does not need Qt Widgets,
# QApplication, or a display server. Keep its tests in a separate executable so
# parser regressions can be built and run independently from the GUI suite.
add_executable(MarkdownParsingTests
    markdown_parsing_main.cpp
    markdownparser_tests.cpp
    markdownparserbackend_tests.cpp
    markdown_table_model_tests.cpp
)

target_include_directories(MarkdownParsingTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(MarkdownParsingTests PRIVATE
    ReminiMarkdownObjects
    Catch2::Catch2
)

# Application sources are compiled once by ReminiCoreObjects (see the top-level
# CMakeLists.txt). This target only builds the GUI/integration test translation
# units; parser-only tests live in MarkdownParsingTests above.
add_executable(CatchTests
    main.cpp
    MkEdit_Tests.cpp
    mktextdocument_tests.cpp
    tabledata_tests.cpp
    editcommand_tests.cpp
    NavigationView_Tests.cpp
    RecentFilesDialog_Tests.cpp
)

target_include_directories(CatchTests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(CatchTests PRIVATE
    ReminiCoreObjects
    ReminiMarkdownObjects
    Qt${QT_VERSION_MAJOR}::Test
    Catch2::Catch2
)
