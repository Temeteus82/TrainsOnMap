# 3.22 for the tests' ENVIRONMENT_MODIFICATION property (see the Tests section).
cmake_minimum_required(VERSION 3.22)

# Oldest macOS the app runs on: the Qt 6.12 kit's own minimum. Without this the
# binary only opens on the build machine's macOS or later. Must precede
# project(); ignored on other platforms.
set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Minimum macOS version")

project(TrainsOnMap
    VERSION 0.2.0
    DESCRIPTION "Live Finnish train positions and track geometry on a Qt6 map"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Windows.h defines min/max as macros, which then eat any unparenthesised
# std::min/std::max in a TU that pulls it in (directly or through a Qt private
# header). Suppressing the macros once here covers every call site and anything
# added later — the alternative is remembering to write (std::min)(a, b) forever.
# WIN32_LEAN_AND_MEAN comes along for the ride: it drops winsock1, which Qt's
# networking would otherwise clash with.
if(WIN32)
    add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Floor is 6.12 (the LTS), not QtLocation/QtPositioning's 6.5+: TimetableModel
# uses QRangeModel (QtCore, since 6.10).
#
# TRAINSONMAP_BUILD_APP=OFF configures the tests alone (R3-L8). The app needs a
# source-built maplibre-native-qt; the tests need neither it nor Gui, Quick or
# Location, which is what lets CI (.github/workflows/ci.yml) run them on a
# stock Qt kit.
option(TRAINSONMAP_BUILD_APP "Build the application (needs QMapLibre), not only the tests" ON)

set(_qt_components Core Qml Network Positioning WebSockets Concurrent Test)
if(TRAINSONMAP_BUILD_APP)
    list(APPEND _qt_components Gui Quick Location)
endif()
find_package(Qt6 6.12 REQUIRED COMPONENTS ${_qt_components})

# Vector basemap: maplibre-native-qt provides the "maplibre" geoservices plugin
# and the MapLibre.Location QML module. Add its install prefix to
# CMAKE_PREFIX_PATH (or set QMapLibre_DIR to <prefix>/lib/cmake/QMapLibre).
if(TRAINSONMAP_BUILD_APP)
    find_package(QMapLibre REQUIRED COMPONENTS Core Location)
endif()

qt_standard_project_setup(REQUIRES 6.12)

# QML files live in a subdirectory; opt in to the modern qmldir handling so a
# qmldir is generated for each QML dir (QTP0004, Qt 6.8+). Guard on the Qt
# policy var — if(POLICY ...) only matches CMake policies, never Qt ones.
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

# ---- Delay forecast (aGrUM) --------------------------------------------------
# Per-stop delay forecasts come from a Bayesian network evaluated with aGrUM
# (https://agrum.gitlab.io, LGPLv3 OR MIT; used here under MIT). Off by default:
# aGrUM is not packaged anywhere, so it is source-built into a prefix first (see
# README "Delay forecast"). With the option OFF, trainsonmap_bayes is a stub
# whose DelayPredictor is never available and the panel shows no forecast.
#
# trainsonmap_bayes is its own library so that only it is C++20 (aGrUM's
# requirement) and only it sees aGrUM's headers; DelayPredictor.h is plain C++17.
option(TRAINSONMAP_WITH_AGRUM "Per-stop delay forecasts via aGrUM (needs AGRUM_PREFIX)" OFF)
if(TRAINSONMAP_WITH_AGRUM)
    set(AGRUM_PREFIX "$ENV{HOME}/opt/agrum" CACHE PATH "aGrUM install prefix")
    # Not find_package(aGrUM): its aGrUMConfig.cmake includes the target file of
    # every aGrUM module unconditionally, so a BN-only install (all this needs)
    # fails to load. Import just the two module targets instead.
    find_path(AGRUM_CMAKE_DIR agrumBN-targets.cmake
              PATHS "${AGRUM_PREFIX}" PATH_SUFFIXES lib/cmake/aGrUM REQUIRED NO_DEFAULT_PATH)
    find_package(Threads REQUIRED)
    include("${AGRUM_CMAKE_DIR}/agrumBASE-targets.cmake")
    include("${AGRUM_CMAKE_DIR}/agrumBN-targets.cmake")

    add_library(trainsonmap_bayes STATIC src/DelayPredictor.h src/DelayPredictor.cpp src/DelayBuckets.h)
    set_target_properties(trainsonmap_bayes PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(trainsonmap_bayes PRIVATE agrumBN agrumBASE)
    # aGrUM builds itself with GUM_NO_INLINE on MinGW but does not export the
    # define; without it our inline copies clash with the library's (lld on COFF).
    if(MINGW)
        target_compile_definitions(trainsonmap_bayes PRIVATE GUM_NO_INLINE)
    endif()
else()
    add_library(trainsonmap_bayes STATIC src/DelayPredictor.h src/DelayPredictorStub.cpp)
endif()
target_include_directories(trainsonmap_bayes PUBLIC src)
target_link_libraries(trainsonmap_bayes PUBLIC Qt6::Core)

# ---- Application -------------------------------------------------------------
# Everything from here to the matching endif() above the Tests section; left
# unindented so the option did not touch every line of it.
if(TRAINSONMAP_BUILD_APP)

qt_add_executable(TrainsOnMap
    src/main.cpp
    src/DigitrafficClient.h     src/DigitrafficClient.cpp
    src/TrainListModel.h        src/TrainListModel.cpp
    src/TrackService.h          src/TrackService.cpp
    src/RailGraph.h             src/RailGraph.cpp
    src/TrainDetailsService.h   src/TrainDetailsService.cpp
    src/TimetableModel.h        src/TimetableModel.cpp
    src/TimetableFilterModel.h  src/TimetableFilterModel.cpp
    src/TrainFilterModel.h      src/TrainFilterModel.cpp
    src/CompositionModel.h      src/CompositionModel.cpp
    src/DigitrafficMqttClient.h src/DigitrafficMqttClient.cpp
    src/StationListModel.h      src/StationListModel.cpp
    src/StationBoardModel.h     src/StationBoardModel.cpp
    src/StationBoardService.h   src/StationBoardService.cpp
    src/WeatherStationModel.h   src/WeatherStationModel.cpp
    src/FmiWeatherClient.h      src/FmiWeatherClient.cpp
    src/Projection.h
    src/MqttCodec.h
    src/DigitrafficFormat.h
    src/FleetMetadata.h
    src/NetworkDiagnostics.h
)

# The theme palette and the type scale are QML singletons (one shared instance
# app-wide).
set_source_files_properties(qml/Theme.qml     PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(qml/TypeScale.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Qt generates a development qt.conf that lists the build machine's QML import
# paths. On macOS it lands inside the deployed .app, which then loads MapLibre's
# QML plugin from the QMapLibre install instead of the bundled copy.
set(_no_qtconf "")
if(APPLE)
    set(_no_qtconf NO_GENERATE_QTCONF)
endif()

qt_add_qml_module(TrainsOnMap
    ${_no_qtconf}
    URI TrainsOnMap
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/TrainMarker.qml
        qml/InfoPanel.qml
        qml/TrainDetailPanel.qml
        qml/StationBoardPanel.qml
        qml/TrainListPanel.qml
        qml/Card.qml
        qml/ThinScrollBar.qml
        qml/IconButton.qml
        qml/ToggleRow.qml
        qml/CollapseButton.qml
        qml/Theme.qml
        qml/TypeScale.qml
        qml/AppIcon.qml
)

# Pre-baked national rail network (scripts/bake_rails.py), embedded so the app
# never fetches track geometry over the network at launch. Already compressed
# (qCompress container), loaded at startup by TrackService.
qt_add_resources(TrainsOnMap "raildata"
    PREFIX "/data"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources"
    FILES resources/rails.geojson.qz resources/rails.wgs84.geojson)

# POI category icons for the basemap's poi_major layer (UI audit U3-O3). CARTO's
# sprite holds a single icon, so these are registered with the map from QML
# (Main.qml, ImageParameter) and read back as ":/poi/<category>.svg".
qt_add_resources(TrainsOnMap "poiicons"
    PREFIX "/poi"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/poi"
    FILES resources/poi/civic.svg resources/poi/culture.svg resources/poi/education.svg
          resources/poi/health.svg resources/poi/lodging.svg resources/poi/shop.svg
          resources/poi/sport.svg resources/poi/transport.svg resources/poi/worship.svg)

# Application icon, embedded for the runtime window/taskbar icon (set via
# QGuiApplication::setWindowIcon in main.cpp -> ":/appicon.png"). Regenerate the
# raster assets from the SVG master with scripts/make_icons.sh.
qt_add_resources(TrainsOnMap "appicon"
    PREFIX "/"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon"
    FILES resources/icon/appicon.png)

# Windows: embed the multi-size .ico as the executable's shell icon. The .rc is
# configured with an absolute path so windres resolves it from any working dir.
if(WIN32)
    set(TRAINSONMAP_ICON_ICO "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/appicon.ico")
    configure_file(resources/icon/appicon.rc.in
                   "${CMAKE_CURRENT_BINARY_DIR}/appicon.rc" @ONLY)
    target_sources(TrainsOnMap PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/appicon.rc")
endif()

# macOS: ship the .icns as a bundle resource (regenerate from the SVG master with
# scripts/make_icns.sh) and point the generated Info.plist at it. The bundle
# metadata (identifier/version/copyright) below feeds Qt's default Info.plist
# template; MACOSX_BUNDLE is enabled on the target so an .app is produced.
if(APPLE)
    set(MACOSX_BUNDLE_ICNS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/appicon.icns")
    set_source_files_properties("${MACOSX_BUNDLE_ICNS}" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(TrainsOnMap PRIVATE "${MACOSX_BUNDLE_ICNS}")
endif()

# So the generated QML type-registration unit can find the class headers
# (it probes them via __has_include(<Header.h>)).
target_include_directories(TrainsOnMap PRIVATE src)

# The version the app identifies itself with to Digitraffic (DigitrafficFormat.h).
target_compile_definitions(TrainsOnMap PRIVATE TRAINSONMAP_VERSION="${PROJECT_VERSION}")

target_link_libraries(TrainsOnMap PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
    Qt6::Positioning
    Qt6::Location
    Qt6::WebSockets
    Qt6::Concurrent
    QMapLibre::Core
    QMapLibre::Location
    trainsonmap_bayes
)

# The learned delay network (scripts/train_delay_model.py), read by
# TrainDetailsService as ":/models/delay.bifxml". Only aGrUM builds can use it.
if(TRAINSONMAP_WITH_AGRUM)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/models/delay.bifxml")
        qt_add_resources(TrainsOnMap "delaymodel"
            PREFIX "/models"
            BASE "${CMAKE_CURRENT_SOURCE_DIR}/resources/models"
            FILES resources/models/delay.bifxml)
    else()
        message(WARNING "TRAINSONMAP_WITH_AGRUM is ON but resources/models/delay.bifxml is missing "
                        "(run scripts/train_delay_model.py); the app will show no forecasts.")
    endif()
endif()

# Place the executable under build/bin/. This also avoids a name clash on
# case-sensitive/extension-less platforms (Linux, macOS): qt_add_qml_module
# creates a "TrainsOnMap" *directory* in the build root for the QML module, which
# would collide with an extension-less "TrainsOnMap" executable emitted there.
# (Windows is unaffected — it emits TrainsOnMap.exe.)
set_target_properties(TrainsOnMap PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    # GUI-subsystem app in Release (no stray console window on launch); Debug
    # keeps the console attached so qDebug/log output is visible while developing.
    WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>
    # macOS: build a relocatable TrainsOnMap.app. MACOSX_BUNDLE is a no-op off Apple,
    # so plain ON is safe cross-platform (a genex here would defeat TARGET_BUNDLE_DIR).
    MACOSX_BUNDLE ON
    MACOSX_BUNDLE_BUNDLE_NAME "TrainsOnMap"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.trainsonmap.TrainsOnMap"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "appicon.icns"
    MACOSX_BUNDLE_COPYRIGHT "© 2025 TrainsOnMap"
)

# Registers the MapLibre QML import path for tooling and, on macOS, copies the
# maplibre geoservices plugin into the .app. Needs RUNTIME_OUTPUT_DIRECTORY set.
qmaplibre_location_setup_plugins(TrainsOnMap)
if(APPLE)
    # That copy happens at configure time and overwrites the deployed, signed
    # plugin. Relink after every configure so the POST_BUILD deploy steps below
    # run again; otherwise the bundle's signature stays broken.
    file(TOUCH "${CMAKE_BINARY_DIR}/configured.stamp")
    set_property(TARGET TrainsOnMap APPEND PROPERTY
        LINK_DEPENDS "${CMAKE_BINARY_DIR}/configured.stamp")
endif()
get_filename_component(_qmaplibre_prefix "${QMapLibre_DIR}/../../.." ABSOLUTE)
if(NOT WIN32 AND NOT APPLE)
    # Linux runs straight from the build tree (no deploy step), so point the app
    # at the MapLibre plugin + QML module in their install prefix (main.cpp).
    target_compile_definitions(TrainsOnMap PRIVATE
        TRAINSONMAP_MAPLIBRE_PREFIX="${_qmaplibre_prefix}")
    # A QMapLibre install carries no RUNPATH of its own, so libQMapLibreLocation
    # can't find its sibling libQMapLibreQuickPrivate. DT_RPATH (unlike the
    # default DT_RUNPATH) also applies to those indirect dependencies.
    target_link_options(TrainsOnMap PRIVATE "LINKER:--disable-new-dtags")
endif()

# Basemap styles (CARTO Positron / Dark Matter), shipped next to the executable
# and loaded as asset://styles/... so the style — and with it the rails layer —
# never waits on the network; only the basemap tiles, glyphs and sprites do.
# MapLibre resolves asset:// against the executable's directory (Contents/MacOS
# inside the .app). Copied before the deploy steps below so they get signed.
if(APPLE)
    # codesign treats everything in Contents/MacOS as code and refuses plain data
    # files there ("code object is not signed at all ... styles/positron.json"),
    # so the styles live in Contents/Resources and Contents/MacOS/styles is a
    # relative symlink to them, which keeps asset://styles/... resolving. The
    # rm clears a real directory left by builds from before this layout.
    add_custom_command(TARGET TrainsOnMap POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/styles"
                "$<TARGET_BUNDLE_CONTENT_DIR:TrainsOnMap>/Resources/styles"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "$<TARGET_FILE_DIR:TrainsOnMap>/styles"
        COMMAND ${CMAKE_COMMAND} -E create_symlink
                ../Resources/styles "$<TARGET_FILE_DIR:TrainsOnMap>/styles"
        # Left by builds from before NO_GENERATE_QTCONF (see qt_add_qml_module).
        COMMAND ${CMAKE_COMMAND} -E rm -f
                "$<TARGET_BUNDLE_CONTENT_DIR:TrainsOnMap>/Resources/qt.conf"
        COMMENT "Copying basemap styles into the bundle's Resources"
        VERBATIM)
else()
    add_custom_command(TARGET TrainsOnMap POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/resources/styles"
                "$<TARGET_FILE_DIR:TrainsOnMap>/styles"
        COMMENT "Copying basemap styles next to the executable"
        VERBATIM)
    install(DIRECTORY resources/styles DESTINATION bin)
endif()

# On Windows, copy every Qt runtime DLL and plugin the app needs (Qt core libs,
# the "windows" platform plugin, the TLS backend for the wss:// MQTT feed, and
# the QML / QtLocation geoservices / QtPositioning plugins) next to the .exe in
# bin/ as a post-build step, so the freshly built app runs without a Qt on PATH.
# windeployqt scans the QML sources (--qmldir) to resolve the QML import plugins.
if(WIN32)
    get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_exe}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET TrainsOnMap POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-translations
                    --compiler-runtime
                    --qmldir "${CMAKE_SOURCE_DIR}/qml"
                    --qmlimport "${_qmaplibre_prefix}/qml"
                    "$<TARGET_FILE:TrainsOnMap>"
            COMMENT "windeployqt: bundling Qt DLLs and QML/geoservices/TLS plugins next to the .exe"
            VERBATIM)
        # windeployqt only knows Qt's own plugins and DLLs: copy the QMapLibre
        # DLLs next to the .exe and the maplibre geoservices plugin beside Qt's.
        add_custom_command(TARGET TrainsOnMap POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    $<TARGET_RUNTIME_DLLS:TrainsOnMap> "$<TARGET_FILE_DIR:TrainsOnMap>"
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:TrainsOnMap>/geoservices"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:QMapLibre::PluginGeoServices>"
                    "$<TARGET_FILE_DIR:TrainsOnMap>/geoservices"
            COMMENT "Bundling QMapLibre DLLs and the maplibre geoservices plugin"
            COMMAND_EXPAND_LISTS
            VERBATIM)
    else()
        message(WARNING "windeployqt not found near ${_qt_bin_dir}; "
                        "the built .exe will need Qt DLLs on PATH to run.")
    endif()
endif()

# On macOS, copy the Qt frameworks and plugins the app needs (QML imports, the
# QtLocation geoservices + QtPositioning plugins, the TLS backend for the wss://
# MQTT feed) into TrainsOnMap.app/Contents/{Frameworks,PlugIns} as a post-build
# step, so the bundle runs standalone without a Qt install. macdeployqt scans the
# QML sources (-qmldir) to resolve the QML import plugins.
if(APPLE)
    get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_exe}" DIRECTORY)

    # AppleDouble sidecars (._Foo, left behind when the tree is copied across a
    # filesystem without native xattrs) survive incremental builds and break
    # macdeployqt's codesign pass -- "._QtFoo: code object is not signed at all"
    # per framework, then "a sealed resource is missing or invalid" for the whole
    # .app. Strip them before macdeployqt runs, not after: it signs each framework
    # as it copies it. -m deletes the sidecars outright rather than merging their
    # stale attributes back onto the freshly built binaries.
    find_program(DOT_CLEAN_EXECUTABLE dot_clean HINTS /usr/sbin)
    if(DOT_CLEAN_EXECUTABLE)
        add_custom_command(TARGET TrainsOnMap POST_BUILD
            COMMAND "${DOT_CLEAN_EXECUTABLE}" -m "$<TARGET_BUNDLE_DIR:TrainsOnMap>"
            COMMENT "dot_clean: stripping AppleDouble sidecars that break codesign"
            VERBATIM)
    endif()

    find_program(MACDEPLOYQT_EXECUTABLE macdeployqt HINTS "${_qt_bin_dir}")
    if(MACDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET TrainsOnMap POST_BUILD
            COMMAND "${MACDEPLOYQT_EXECUTABLE}"
                    "$<TARGET_BUNDLE_DIR:TrainsOnMap>"
                    "-qmldir=${CMAKE_SOURCE_DIR}/qml"
                    "-qmlimport=${_qmaplibre_prefix}/qml"
                    -no-strip
            COMMENT "macdeployqt: bundling Qt frameworks and QML/geoservices/TLS plugins into the .app"
            VERBATIM)

        # macdeployqt rewrites dependency references into the bundle but leaves
        # the linker's absolute rpath for the build-machine Qt (e.g.
        # /opt/homebrew/lib) on the executable. Several Qt frameworks still name
        # their siblings as bare @rpath/QtCore.framework/..., and dyld consults
        # the main executable's rpaths to resolve those -- so that leftover entry
        # is a live route out of the bundle, and a second copy of QtCore/QtGui
        # gets loaded from the build machine's Qt ("Class ... is implemented in
        # both ... This may cause spurious casting failures and mysterious
        # crashes"). It only reproduces where that Qt is still installed, so it
        # passes local testing and fails elsewhere. Strip those rpaths and
        # re-sign, strictly after macdeployqt -- it needs them while resolving
        # what to copy.
        add_custom_command(TARGET TrainsOnMap POST_BUILD
            COMMAND "${CMAKE_SOURCE_DIR}/scripts/seal_bundle_rpaths.sh"
                    "$<TARGET_BUNDLE_DIR:TrainsOnMap>"
            COMMENT "seal_bundle_rpaths: removing rpaths that escape the .app, then re-signing"
            VERBATIM)
    else()
        message(WARNING "macdeployqt not found near ${_qt_bin_dir}; "
                        "the built .app will need a Qt install to run.")
    endif()

    # `cmake --build --preset macos-clang --target dmg` wraps the deployed bundle
    # into a distributable TrainsOnMap-<version>.dmg (with the usual drag-to-
    # /Applications layout). Depends on the app target so the bundle is built and
    # macdeployqt has run first. Not part of ALL — invoke it explicitly.
    set(TRAINSONMAP_DMG "${CMAKE_BINARY_DIR}/bin/TrainsOnMap-${PROJECT_VERSION}.dmg")
    add_custom_target(dmg
        COMMAND codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:TrainsOnMap>"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/dmg-staging"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/dmg-staging"
        # ditto, not `cmake -E copy_directory`: that follows symlinks, which
        # breaks the frameworks' signatures and doubles the bundle size.
        COMMAND ditto
                "$<TARGET_BUNDLE_DIR:TrainsOnMap>"
                "${CMAKE_BINARY_DIR}/dmg-staging/TrainsOnMap.app"
        COMMAND ${CMAKE_COMMAND} -E create_symlink /Applications
                "${CMAKE_BINARY_DIR}/dmg-staging/Applications"
        COMMAND ${CMAKE_COMMAND} -E rm -f "${TRAINSONMAP_DMG}"
        COMMAND hdiutil create -volname "TrainsOnMap"
                -srcfolder "${CMAKE_BINARY_DIR}/dmg-staging"
                -ov -format UDZO "${TRAINSONMAP_DMG}"
        # Its /Applications link would send qmlimportscanner, which scans the
        # source tree on every configure, through every installed app.
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/dmg-staging"
        DEPENDS TrainsOnMap
        COMMENT "Packaging ${TRAINSONMAP_DMG}"
        VERBATIM)
endif()

install(TARGETS TrainsOnMap
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION bin)

endif()   # TRAINSONMAP_BUILD_APP

# ---- Tests (Tier-2 routing core) ---------------------------------------------
# RailGraph is pure (QtCore + QtPositioning), so it's unit-tested directly with
# QtTest — both on a synthetic fixture network and a smoke test over the real
# baked blob. Run with: ctest --test-dir build/<preset> --output-on-failure
enable_testing()

# Everything the tests exercise, compiled once (R3-L9). Each test used to list
# the sources it needed, so RailGraph.cpp was built seven times over. Tests-only:
# the app keeps its own source list, because qt_add_qml_module registers the
# QML_ELEMENT types from the target that compiles them.
qt_add_library(trainsonmap_testcore STATIC
    src/DigitrafficClient.h     src/DigitrafficClient.cpp
    src/TrainListModel.h        src/TrainListModel.cpp
    src/TrackService.h          src/TrackService.cpp
    src/RailGraph.h             src/RailGraph.cpp
    src/TrainDetailsService.h   src/TrainDetailsService.cpp
    src/TimetableModel.h        src/TimetableModel.cpp
    src/TimetableFilterModel.h  src/TimetableFilterModel.cpp
    src/TrainFilterModel.h      src/TrainFilterModel.cpp
    src/CompositionModel.h      src/CompositionModel.cpp
    src/DigitrafficMqttClient.h src/DigitrafficMqttClient.cpp
    src/StationListModel.h      src/StationListModel.cpp
    src/StationBoardModel.h     src/StationBoardModel.cpp
    src/StationBoardService.h   src/StationBoardService.cpp
    src/Projection.h
    src/MqttCodec.h
    src/DigitrafficFormat.h
    src/FleetMetadata.h
    src/NetworkDiagnostics.h)
target_include_directories(trainsonmap_testcore PUBLIC src)
target_compile_definitions(trainsonmap_testcore PUBLIC TRAINSONMAP_VERSION="${PROJECT_VERSION}")
target_link_libraries(trainsonmap_testcore PUBLIC
    trainsonmap_bayes
    Qt6::Core Qt6::Qml Qt6::Network Qt6::WebSockets Qt6::Positioning Qt6::Concurrent)

qt_add_executable(tst_railgraph
    tests/tst_railgraph.cpp)
target_link_libraries(tst_railgraph PRIVATE trainsonmap_testcore Qt6::Test)
target_compile_definitions(tst_railgraph PRIVATE
    RAILS_BLOB="${CMAKE_CURRENT_SOURCE_DIR}/resources/rails.geojson.qz")
add_test(NAME railgraph COMMAND tst_railgraph)

# Contrast floors (UI audit U3-W4): the map-drawn and on-card Theme tokens, and
# every basemap label, against the grounds in the vendored styles. Stdlib-only
# Python; skipped where no interpreter is found.
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME contrast
             COMMAND Python3::Interpreter -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/check_contrast.py)
endif()

# TimetableModel is a QRangeModel subclass (Qt 6.10+); this pins the role table
# auto-derived from TimetableStop's Q_PROPERTYs to the names the QML detail panel
# binds to, plus the setStops()/clear()/count contract. Links Qt6::Qml for the
# QtQmlIntegration header (the QML_ELEMENT macros in TimetableModel.h).
qt_add_executable(tst_timetablemodel
    tests/tst_timetablemodel.cpp)
target_link_libraries(tst_timetablemodel PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME timetablemodel COMMAND tst_timetablemodel)

# TimetableFilterModel is the proxy that makes the timetable ListView virtualise by
# dropping passing points from the row set. Pinned against the real TimetableModel
# so the cached "stopping" role stays tied to the QRangeModel-derived role table.
qt_add_executable(tst_timetablefilter
    tests/tst_timetablefilter.cpp)
target_link_libraries(tst_timetablefilter PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME timetablefilter COMMAND tst_timetablefilter)

# TrainFilterModel backs the sidebar train list — the keyboard/assistive path to
# selecting a train (UI audit U2-C1). Pinned against the real TrainListModel: the
# proxy resolves its role numbers from the source's roleNames(), so a stub with a
# different role table would exercise the wrong code.
qt_add_executable(tst_trainfilter
    tests/tst_trainfilter.cpp)
target_link_libraries(tst_trainfilter PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME trainfilter COMMAND tst_trainfilter)

# CompositionModel is the same QRangeModel idiom (Qt 6.10+) for the carriage strip;
# this pins the role table auto-derived from CompositionVehicle's Q_PROPERTYs — the
# QStringList `amenities` role included — to the names the QML carriage delegate binds
# to, plus the setVehicles()/clear()/count contract.
qt_add_executable(tst_compositionmodel
    tests/tst_compositionmodel.cpp)
target_link_libraries(tst_compositionmodel PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME compositionmodel COMMAND tst_compositionmodel)

# DigitrafficFormat is header-only and pure QtCore — the timestamp and delay-cause
# formatting the station board and the train detail panel both render. Pinned
# because these started as per-service copies that silently drifted apart.
qt_add_executable(tst_digitrafficformat
    tests/tst_digitrafficformat.cpp)
target_link_libraries(tst_digitrafficformat PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME digitrafficformat COMMAND tst_digitrafficformat)

# MqttCodec is header-only too: the remaining-length varint and PUBLISH parsing
# the MQTT client frames its stream with (CPP2-I10).
qt_add_executable(tst_mqttcodec
    tests/tst_mqttcodec.cpp)
target_link_libraries(tst_mqttcodec PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME mqttcodec COMMAND tst_mqttcodec)

# The MQTT client against a local QWebSocketServer broker: SUBACK return codes,
# the CONNACK and liveness watchdogs, and the reconnect backoff (CPP2-I1/I5/I6).
qt_add_executable(tst_mqttclient
    tests/tst_mqttclient.cpp)
target_link_libraries(tst_mqttclient PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME mqttclient COMMAND tst_mqttclient)

# The nearest-neighbour scan behind marker label declutter. Visiting only j > i
# and writing the one haversine to both rows is a halving that is easy to break
# one-sidedly, and nothing else in the suite touches TrainListModel directly.
qt_add_executable(tst_trainlistmodel
    tests/tst_trainlistmodel.cpp)
target_link_libraries(tst_trainlistmodel PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME trainlistmodel COMMAND tst_trainlistmodel)

# The network-facing services, driven through tests/FakeNetwork.h — a
# QNetworkAccessManager whose replies the test finishes by hand. Both services
# take their manager as a constructor argument for exactly this; nothing else in
# the app passes one. These pin CPP-C1/C2 and CPP-W2, the three fixes the
# 2026-08-28 review shipped without a regression test because there was no seam.
qt_add_executable(tst_traindetailsservice
    tests/tst_traindetailsservice.cpp
    tests/FakeNetwork.h)
target_link_libraries(tst_traindetailsservice PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME traindetailsservice COMMAND tst_traindetailsservice)

# CPP2-C1: the station board's stale-reply guard, same FakeNetwork seam.
qt_add_executable(tst_stationboardservice
    tests/tst_stationboardservice.cpp
    tests/FakeNetwork.h)
target_link_libraries(tst_stationboardservice PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME stationboardservice COMMAND tst_stationboardservice)

qt_add_executable(tst_digitrafficclient
    tests/tst_digitrafficclient.cpp
    tests/FakeNetwork.h)
target_link_libraries(tst_digitrafficclient PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME digitrafficclient COMMAND tst_digitrafficclient)

# The delay-forecast discretisation shared with scripts/train_delay_model.py.
# Header-only QtCore, so it runs with or without aGrUM (CI included).
qt_add_executable(tst_delaybuckets
    tests/tst_delaybuckets.cpp)
target_link_libraries(tst_delaybuckets PRIVATE trainsonmap_testcore Qt6::Test)
add_test(NAME delaybuckets COMMAND tst_delaybuckets)

# DelayPredictor proper, against a hand-written network with known posteriors.
if(TRAINSONMAP_WITH_AGRUM)
    qt_add_executable(tst_delaypredictor
        tests/tst_delaypredictor.cpp)
    target_link_libraries(tst_delaypredictor PRIVATE trainsonmap_testcore Qt6::Test)
    target_compile_definitions(tst_delaypredictor PRIVATE
        DELAY_FIXTURE="${CMAKE_CURRENT_SOURCE_DIR}/tests/data/delay_fixture.bifxml"
        SHIPPED_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/resources/models/delay.bifxml")
    add_test(NAME delaypredictor COMMAND tst_delaypredictor)
endif()

# Only the app gets windeployqt'd, so on Windows the test exes have no Qt DLLs
# beside them and ctest fails them all with 0xc0000135 unless the kit happens to
# be on PATH. Prepend it for every registered test rather than deploying each
# one; reading the DIRECTORY TESTS property covers tests added later too.
if(WIN32)
    # Looked up here too: the app's deploy block sets it only when the app is built.
    get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_exe}" DIRECTORY)
    file(TO_NATIVE_PATH "${_qt_bin_dir}" _qt_bin_dir_native)
    get_property(_all_tests DIRECTORY PROPERTY TESTS)
    set_tests_properties(${_all_tests} PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${_qt_bin_dir_native}")
endif()
