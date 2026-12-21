cmake_minimum_required(VERSION 3.29 FATAL_ERROR)

project(fe VERSION 0.18.0)

include(CMakePackageConfigHelpers)
include(GenerateExportHeader)
include(GNUInstallDirs)

if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Choose the type of build." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "MinSizeRel" "RelWithDebInfo")
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(PROJECT_IS_TOP_LEVEL)
    # Make `make test`/`ninja test` build first instead of testing a stale binary.
    set(CMAKE_SKIP_TEST_ALL_DEPENDENCY FALSE)
    include(CTest) # defines BUILD_TESTING
endif()

# CONFIGURE_DEPENDS so that a new header re-runs CMake instead of silently going uninstalled.
file(GLOB fe_headers CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/include/fe/*.h")

# An OBJECT library so that a consumer can compile it into one shared library of its own;
# every other consumer then resolves these symbols there instead of carrying a copy.
add_library(fe OBJECT)
# So that `fe::fe` names the target whether fe is embedded or found via find_package.
add_library(fe::fe ALIAS fe)

target_sources(fe
    PRIVATE
        src/fe/bitset.cpp
        src/fe/cli.cpp
        src/fe/diag.cpp
        src/fe/dl.cpp
        src/fe/driver.cpp
        src/fe/error.cpp
        src/fe/loc.cpp
        src/fe/log.cpp
        src/fe/profile.cpp
        src/fe/snippet.cpp
        src/fe/src.cpp
        src/fe/sym.cpp
        src/fe/sys.cpp
        src/fe/term.cpp
        src/fe/utf8.cpp
    PUBLIC
        FILE_SET headers
        BASE_DIRS include
        TYPE HEADERS
        FILES ${fe_headers}
)
target_compile_features(fe PUBLIC cxx_std_23)
target_link_libraries(fe PRIVATE ${CMAKE_DL_LIBS})
set_target_properties(fe PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_definitions(fe PUBLIC _CTYPE_DISABLE_MACROS)
    target_compile_options(fe PUBLIC /utf-8 /wd4146 /wd4245)
endif()

# PUBLIC, since fe::u128 must be the same type in fe and in everything that links it.
option(FE_NO_INT128 "If ON, fe::u128 is the portable fe::UInt128 even where the compiler has a native one, as on MSVC." OFF)
if(FE_NO_INT128)
    target_compile_definitions(fe PUBLIC FE_NO_INT128)
endif()

# A distribution that packages unordered_dense on its own would otherwise conflict with our copy of its headers.
option(FE_USE_SYSTEM_UNORDERED_DENSE "If ON, use an installed unordered_dense instead of the bundled one." OFF)

if(NOT TARGET svector::svector)
    add_subdirectory(submodules/svector SYSTEM)
endif()
target_link_libraries(fe PUBLIC $<BUILD_INTERFACE:svector::svector>)

if(FE_USE_SYSTEM_UNORDERED_DENSE)
    find_package(unordered_dense CONFIG REQUIRED GLOBAL) # GLOBAL, so a parent project that links fe sees it too.
    target_link_libraries(fe PUBLIC unordered_dense::unordered_dense)
else()
    if(NOT TARGET unordered_dense::unordered_dense)
        add_subdirectory(submodules/unordered_dense SYSTEM)
    endif()
    target_link_libraries(fe PUBLIC $<BUILD_INTERFACE:unordered_dense::unordered_dense>)
endif()

# Windows resolves an exported vtable only through __declspec(dllimport); see FE_API on fe::Diag.
generate_export_header(fe
    BASE_NAME FE
    EXPORT_MACRO_NAME FE_API
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/include/fe/api.h
)
target_sources(fe
    PUBLIC
        FILE_SET headers
        BASE_DIRS ${CMAKE_CURRENT_BINARY_DIR}/include
        FILES ${CMAKE_CURRENT_BINARY_DIR}/include/fe/api.h
)
# CMake defines <target>_EXPORTS on its own only for a SHARED or MODULE library, so an OBJECT library
# leaves it to whoever links it into a shared library of their own.
target_compile_definitions(fe PRIVATE fe_EXPORTS)
# A standalone build has no shared library to export from.
if(PROJECT_IS_TOP_LEVEL)
    target_compile_definitions(fe PUBLIC FE_STATIC_DEFINE)
endif()

# An embedded fe is linked into its consumer, which decides whether to re-export it.
option(FE_INSTALL "If ON, generate install rules for fe." ${PROJECT_IS_TOP_LEVEL})

if(FE_INSTALL)
    # Public headers include these, so an installed fe ships them alongside its own.
    install(FILES submodules/svector/include/ankerl/svector.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/ankerl")
    install(FILES submodules/svector/LICENSE DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/fe/svector")
    if(NOT FE_USE_SYSTEM_UNORDERED_DENSE)
        install(
            FILES
                submodules/unordered_dense/include/ankerl/stl.h
                submodules/unordered_dense/include/ankerl/unordered_dense.h
            DESTINATION
                "${CMAKE_INSTALL_INCLUDEDIR}/ankerl"
        )
        install(FILES submodules/unordered_dense/LICENSE DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/fe/unordered_dense")
    endif()

    set(targets_export_name "fe-targets")

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/cmake/fe-config-version.cmake"
        VERSION ${fe_VERSION}
        # Every 0.x bump is free to break the API, so only the same minor is compatible.
        COMPATIBILITY SameMinorVersion
    )
    configure_package_config_file(
        cmake/fe-config.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/cmake/fe-config.cmake"
        INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/fe"
    )
    # An embedded fe's objects already live in its consumer's library.
    if(PROJECT_IS_TOP_LEVEL)
        set(fe_objects OBJECTS DESTINATION ${CMAKE_INSTALL_LIBDIR})
    endif()
    install(
        TARGETS fe
        EXPORT ${targets_export_name}
        FILE_SET headers
        ${fe_objects}
    )
    install(
        FILES
            "${CMAKE_CURRENT_BINARY_DIR}/cmake/fe-config.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/cmake/fe-config-version.cmake"
        DESTINATION
            "${CMAKE_INSTALL_LIBDIR}/cmake/fe"
    )
    install(
        EXPORT ${targets_export_name}
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/fe"
        NAMESPACE fe::
    )
    install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/fe")
endif()

if(BUILD_TESTING AND PROJECT_IS_TOP_LEVEL)
    set(DOCTEST_NO_INSTALL ON)
    add_subdirectory(submodules/doctest)
    add_subdirectory(tests)
endif()

# A consumer that embeds FE dresses its own Doxygen in the same theme instead of vendoring a second copy of it.
set(FE_DOXY_AWESOME "${CMAKE_CURRENT_SOURCE_DIR}/submodules/doxygen-awesome-css" CACHE INTERNAL "doxygen-awesome-css as shipped with FE")
set(FE_DOXY_DIR     "${CMAKE_CURRENT_SOURCE_DIR}/docs"                           CACHE INTERNAL "FE's shared Doxygen theme and fixes")

option(FE_BUILD_DOCS "If ON, documentation will be built (requires Doxygen)." OFF)
if(FE_BUILD_DOCS)
    find_package(Doxygen REQUIRED dot)
    add_subdirectory(docs)
endif()
