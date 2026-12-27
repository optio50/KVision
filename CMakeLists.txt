cmake_minimum_required(VERSION 3.14)

set(VER_MAJ 3)
set(VER_MIN 13)
set(VER_PAT 0)
if(NOT DEFINED VER_REL)
    set(VER_REL 0)
endif()
# set(REL_STATUS "rc5")

set(APP_NAME "KVision")
set(ORG_NAME "KVision")
set(ORG_DOMAIN "kvision.org")

set(VERSION "${VER_MAJ}.${VER_MIN}.${VER_PAT}")

project(kvision VERSION ${VERSION} HOMEPAGE_URL "https://github.com/optio50/KVision" LANGUAGES C CXX)

enable_testing()

include(GNUInstallDirs)

if(DEFINED VER_REL AND ${VER_REL} GREATER 0)
    set(VERSION "${VERSION}-${VER_REL}")
endif()

if(DEFINED REL_STATUS)
    set(VERSION "${VERSION}-${REL_STATUS}")
endif()

### Packager and Git commit
execute_process(COMMAND git -C ${CMAKE_SOURCE_DIR} log --pretty=format:%h -n 1
    OUTPUT_VARIABLE GIT_COMMIT
    ERROR_QUIET
)

# Configure again whenever a commit is made, so the commit shown in the version is the one that was built.
foreach(git_file HEAD logs/HEAD)
    if(EXISTS "${CMAKE_SOURCE_DIR}/.git/${git_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/.git/${git_file}")
    endif()
endforeach()

if(NOT DEFINED PACKAGER)
    if ("${GIT_COMMIT}" STREQUAL "")
        set(PACKAGER "SRC")
    else()
        set(PACKAGER "GIT")
    endif()
endif()

if ("${GIT_COMMIT}" STREQUAL "")
    set(GIT_COMMIT "N/A")
endif()

set(VERSION "${VERSION} ${PACKAGER}.${GIT_COMMIT} (${CMAKE_SYSTEM_PROCESSOR})")
###

add_compile_definitions(
    $<$<COMPILE_LANGUAGE:C,CXX>:APP_NAME="${APP_NAME}">
    $<$<COMPILE_LANGUAGE:C,CXX>:APP_VERSION="${VERSION}">
    $<$<COMPILE_LANGUAGE:C,CXX>:ORG_NAME="${ORG_NAME}">
    $<$<COMPILE_LANGUAGE:C,CXX>:ORG_DOMAIN="${ORG_DOMAIN}">
)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Fix build on LP for Ubuntu 20.04
SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")

if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT ANDROID)
    add_compile_options(
        -Werror
        -pedantic-errors

        -Wall
        -Wextra
        -Wpedantic

        -Wcast-align
        -Wcast-qual
        # -Wconversion
        -Wctor-dtor-privacy
        -Wduplicated-branches
        -Wduplicated-cond
        -Wextra-semi
        -Wfloat-equal
        -Wlogical-op
        -Wnon-virtual-dtor
        -Wold-style-cast
        # -Woverloaded-virtual
        -Wredundant-decls
        # -Wsign-conversion
        # -Wsign-promo
    )
endif()

# Disable use of C++ API deprecated in Qt 5.15
add_compile_definitions(QT_DISABLE_DEPRECATED_BEFORE=0x050F00)

# QtCreator supports the following variables for Android, which are identical to qmake Android variables.
# Check https://doc.qt.io/qt/deployment-android.html for more information.
# They need to be set before the find_package(...) calls below.

#if(ANDROID)
#    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
#    if (ANDROID_ABI STREQUAL "armeabi-v7a")
#        set(ANDROID_EXTRA_LIBS
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libcrypto.so
#            ${CMAKE_CURRENT_SOURCE_DIR}/path/to/libssl.so)
#    endif()
#endif()

set(QT_LINK_DEPENDENCIES Core Quick Multimedia Network Widgets)

# FFmpeg comes from the system packages installed by install.sh.
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBAV REQUIRED
    libavformat
    libavcodec
    libavutil
    libswscale
    libswresample
    libavdevice
)
# YouTube in Watch TV. The cameras build and run without it.
pkg_check_modules(MPV IMPORTED_TARGET mpv)
if(NOT MPV_FOUND)
    message(STATUS "libmpv was not found. YouTube in Watch TV is left out. Cameras are unaffected.")
endif()
pkg_check_modules(X11LIB REQUIRED IMPORTED_TARGET x11)
# Hold to talk. When this is missing the tile is silenced, as before.
pkg_check_modules(WEBRTC IMPORTED_TARGET webrtc-audio-processing)
include_directories(${LIBAV_INCLUDE_DIRS})

find_package(QT NAMES Qt5 COMPONENTS ${QT_LINK_DEPENDENCIES} QuickCompiler LinguistTools REQUIRED)
find_package(Qt5 5.12 COMPONENTS ${QT_LINK_DEPENDENCIES} QuickCompiler LinguistTools REQUIRED)

file(GLOB TS_FILES "${CMAKE_SOURCE_DIR}/translations/*.ts")

set_source_files_properties(${TS_FILES} PROPERTIES OUTPUT_LOCATION "${CMAKE_SOURCE_DIR}/translations")
if (${QT_VERSION_MAJOR} GREATER 5)
    qt_add_translation(QM_FILES ${TS_FILES})
else()
    qt5_add_translation(QM_FILES ${TS_FILES})
endif()


if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    if (${QT_VERSION_MAJOR} GREATER 5)
        qt_add_resources(RESOURCES kvision.qrc)
    else()
        qt5_add_resources(RESOURCES kvision.qrc)
    endif()
else()
    qtquick_compiler_add_resources(RESOURCES kvision.qrc)
endif()

set(PROJ_FILES
    src/main.cpp
    src/consolequiet.cpp src/consolequiet.h
    src/ffmpeglog.cpp src/ffmpeglog.h
    src/tvguidecatalog.cpp src/tvguidecatalog.h
    src/youtubechannels.cpp src/youtubechannels.h
    src/youtuberesolve.cpp src/youtuberesolve.h
    src/youtubempv.h
    src/clipboard.h
    src/singleapplication.h
    src/singleinstance.h
    src/config.cpp src/config.h
    src/context.cpp src/context.h
    src/eventfilter.h src/eventfilter.cpp
    src/scrollinput.h src/scrollinput.cpp
    src/viewportslayoutmodel.cpp src/viewportslayoutmodel.h
    src/viewportslayoutscollectionmodel.cpp src/viewportslayoutscollectionmodel.h
    src/hikvisionmanager.cpp src/hikvisionmanager.h
    src/loginguard.cpp src/loginguard.h
    src/curlconfig.cpp src/curlconfig.h
    src/settingsseal.cpp src/settingsseal.h
    src/stallwatch.cpp src/stallwatch.h
    src/hwdecode.cpp src/hwdecode.h src/hwdecode_decision.h
    src/eventalert.cpp src/eventalert.h
    src/eventlog.cpp src/eventlog.h
    src/vcaparse.cpp src/vcaparse.h
    src/recordersecrets.cpp src/recordersecrets.h
    src/hikvisionprobe.cpp src/hikvisionprobe.h
    src/rtspaudiocompat.cpp src/rtspaudiocompat.h
    src/hikvisionptzaim.cpp src/hikvisionptzaim.h
    src/camerastatustext.h
    src/hikvisionplayer.cpp src/hikvisionplayer.h
    src/thumbnailprovider.cpp src/thumbnailprovider.h
    src/hikvisionisapi.cpp src/hikvisionisapi.h
    src/hikvisionarchiveplayer.cpp src/hikvisionarchiveplayer.h
    src/archivevideo.cpp src/archivevideo.h src/archiveframe.h
    src/hikvisionvca.cpp src/hikvisionvca.h
    src/hikvisionvcaoverlay.cpp src/hikvisionvcaoverlay.h
    src/hikvisiondownloader.cpp src/hikvisiondownloader.h
    src/hikvisiontalk.cpp src/hikvisiontalk.h src/talkaudio.h
    src/talkecho.cpp src/talkecho.h
    src/talkaacencoder.cpp src/talkaacencoder.h
    src/hikvisionevents.cpp src/hikvisionevents.h src/ptzsnapshot.h src/picturerules.h
    src/otherscoreworker.cpp src/otherscoreworker.h src/otherscore.h
    src/yololive.cpp src/yololive.h src/yololivelist.h
    src/pictureenhance.cpp src/pictureenhance.h
    src/cliprank.cpp src/cliprank.h
    src/pictureindex.cpp src/pictureindex.h src/picturepath.h
    src/detectionsound.cpp src/detectionsoundplayer.h src/detectionsound.h
    src/hikvisioneventlogger.cpp src/hikvisioneventlogger.h
    src/offlinerecorders.h
    src/eventservice.cpp src/eventservice.h
    src/hikvisionbackup.cpp src/hikvisionbackup.h src/backupnotice.h src/backuplogin.h
    src/hikvisioncamerainfo.cpp src/hikvisioncamerainfo.h src/imageschedule.h
    src/hikvisionrecordingspan.cpp src/hikvisionrecordingspan.h
    src/webbrowser.cpp src/webbrowser.h
    src/headlessevents.cpp src/headlessevents.h
    src/hikvisionsetupcheck.cpp src/hikvisionsetupcheck.h
    src/mqttonce.cpp src/mqttonce.h
    src/overlaytext.cpp src/overlaytext.h src/overlayentry.cpp src/overlayentry.h src/overlaylogin.h
    src/layoutbackups.cpp src/layoutbackups.h
    src/systemstats.cpp src/systemstats.h
    src/nvrstatusmanager.cpp src/nvrstatusmanager.h
    src/statuslogin.h
    src/playheadhold.h
    src/talkauth.h
    src/zoneauth.h
    src/audioopen.h
    src/archiveaudio.h
    src/diagnosepass.h
    src/facebuffer.h
    src/windowlock.h
    src/DownloadDialog.qml
    src/NvrStatusDialog.qml
    ${RESOURCES}
    ${TS_FILES}
    ${QM_FILES}
    )

set(QML_IMPORT_PATH "${CMAKE_SOURCE_DIR}/src/imports" CACHE STRING "Additional import path used to resolve QML modules in Qt Creator's code model")

add_subdirectory(src/qmlav)

if(MPV_FOUND)
    list(APPEND PROJ_FILES src/youtubempv.cpp)
else()
    list(APPEND PROJ_FILES src/youtubempv_stub.cpp)
endif()

add_executable(kvision ${PROJ_FILES} ${QMLAV_FILES})

target_include_directories(kvision PRIVATE ${QMLAV_INCLUDE} "${CMAKE_SOURCE_DIR}/src")

target_compile_definitions(kvision
    PRIVATE $<$<OR:$<CONFIG:Debug>,$<CONFIG:RelWithDebInfo>>:QT_QML_DEBUG>
            $<$<BOOL:${MPV_FOUND}>:KVISION_HAVE_MPV>)

foreach (ITEM ${QT_LINK_DEPENDENCIES})
    target_link_libraries(kvision PRIVATE Qt${QT_VERSION_MAJOR}::${ITEM})
endforeach()
target_link_libraries(kvision PRIVATE ${QMLAV_LINK_DEPENDENCIES} PkgConfig::X11LIB)
if(MPV_FOUND)
    target_link_libraries(kvision PRIVATE PkgConfig::MPV)
endif()
if(WEBRTC_FOUND)
    target_compile_definitions(kvision PRIVATE KVISION_HAVE_WEBRTC_APM)
    target_link_libraries(kvision PRIVATE PkgConfig::WEBRTC)
else()
    message(STATUS "libwebrtc-audio-processing was not found. Talk will mute the tile.")
endif()
target_include_directories(kvision PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/inc")
target_link_directories(kvision PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib")
target_link_libraries(kvision PRIVATE hcnetsdk PlayCtrl)
# Use RPATH (not RUNPATH) so transitive deps (libAudioRender.so, libSuperRender.so) loaded
# by libPlayCtrl.so/libhcnetsdk.so can also be found via this path.
if(UNIX)
target_link_options(kvision PRIVATE 
    "LINKER:--disable-new-dtags"
    "LINKER:-rpath-link,${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib"
)
endif()
set_target_properties(kvision PROPERTIES
    BUILD_RPATH "\$ORIGIN/../src/hikvision_sdk/lib"
    INSTALL_RPATH "\$ORIGIN/../${CMAKE_INSTALL_LIBDIR}/kvision"
    BUILD_WITH_INSTALL_RPATH FALSE
    INSTALL_RPATH_USE_LINK_PATH FALSE
)
if (NOT ANDROID)
    set_target_properties(kvision PROPERTIES OUTPUT_NAME "kvision")

    add_executable(diagnose_archive src/diagnose_archive.cpp)
    target_include_directories(diagnose_archive PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/inc")
    target_link_directories(diagnose_archive PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib")
    target_link_libraries(diagnose_archive PRIVATE hcnetsdk PlayCtrl Qt5::Widgets)
    if(UNIX)
    target_link_options(diagnose_archive PRIVATE 
        "LINKER:--disable-new-dtags"
        "LINKER:-rpath-link,${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib"
    )
    endif()
    set_target_properties(diagnose_archive PROPERTIES
        BUILD_RPATH "\$ORIGIN/../src/hikvision_sdk/lib"
    )

    add_executable(diagnose_live src/diagnose_live.cpp)
    target_include_directories(diagnose_live PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/inc")
    target_link_directories(diagnose_live PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib")
    target_link_libraries(diagnose_live PRIVATE hcnetsdk PlayCtrl Qt5::Widgets)
    if(UNIX)
    target_link_options(diagnose_live PRIVATE 
        "LINKER:--disable-new-dtags"
        "LINKER:-rpath-link,${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib"
    )
    endif()
    set_target_properties(diagnose_live PROPERTIES
        BUILD_RPATH "\$ORIGIN/../src/hikvision_sdk/lib"
    )

    add_executable(diagnose_compression src/diagnose_compression.cpp)
    target_include_directories(diagnose_compression PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/inc")
    target_link_directories(diagnose_compression PRIVATE "${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib")
    target_link_libraries(diagnose_compression PRIVATE hcnetsdk PlayCtrl Qt5::Widgets)
    if(UNIX)
    target_link_options(diagnose_compression PRIVATE 
        "LINKER:--disable-new-dtags"
        "LINKER:-rpath-link,${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib"
    )
    endif()
    set_target_properties(diagnose_compression PROPERTIES
        BUILD_RPATH "\$ORIGIN/../src/hikvision_sdk/lib"
    )
endif()

if(NOT ANDROID)
    find_package(GTest QUIET)
    if(GTest_FOUND)
        add_executable(kvision_tests
            src/tests/parser_tests.cpp
            src/loginguard.cpp
            src/settingsseal.cpp
            src/stallwatch.cpp
            src/tests/todo_tests.cpp
            src/cliprank.cpp
            src/pictureindex.cpp
            src/eventalert.cpp
            src/eventlog.cpp
            src/vcaparse.cpp
            src/recordersecrets.cpp
            src/tests/recordersecrets_tests.cpp
            src/tests/playback_tests.cpp
            src/tests/pausedpicture_tests.cpp
            src/tests/hwdecode_tests.cpp
            src/tests/streamgate_tests.cpp
            src/tests/consolequiet_tests.cpp
            src/tests/vaapi_handoff_tests.cpp
            src/tests/linkage_switch_tests.cpp
            src/tests/overlay_trend_tests.cpp
            src/tests/liveaudio_tests.cpp
            src/tests/tempsensor_tests.cpp
            src/rtspaudiocompat.cpp src/rtspaudiocompat.h
            src/tests/rtspaudiocompat_tests.cpp
            src/tests/tvguide_tests.cpp
            src/tests/youtube_tests.cpp
            src/tests/picturerules_tests.cpp
            src/tests/snapshotpicture_tests.cpp
            src/tests/detectionsound_tests.cpp
            src/tests/ptzhome_tests.cpp
            src/tests/imageschedule_tests.cpp
            src/tests/otherscore_tests.cpp
            src/tests/yololive_tests.cpp
            src/ffmpeglog.cpp
        )
        target_compile_definitions(kvision_tests PRIVATE
            KVISION_PLAYCTRL_SO="${CMAKE_SOURCE_DIR}/src/hikvision_sdk/lib/libPlayCtrl.so")
        target_include_directories(kvision_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
        target_link_libraries(kvision_tests PRIVATE GTest::GTest GTest::Main Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui Qt${QT_VERSION_MAJOR}::Network ${LIBAV_LIBRARIES})
        add_test(NAME kvision_tests COMMAND kvision_tests)
    endif()
endif()

set_directory_properties(PROPERTIES CLEAN_NO_CUSTOM true)

if (UNIX AND NOT ANDROID)
    set(CMAKE_INSTALL_PREFIX "/usr")
    install(TARGETS kvision DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "images/128.png" DESTINATION "/usr/share/icons/hicolor/128x128/apps" RENAME "kvision.png")
    install(FILES "images/256.png" DESTINATION "/usr/share/icons/hicolor/256x256/apps" RENAME "kvision.png")
    install(FILES "images/512.png" DESTINATION "/usr/share/icons/hicolor/512x512/apps" RENAME "kvision.png")
    install(FILES "images/512.png" DESTINATION "/usr/share/pixmaps" RENAME "kvision.png")
    install(FILES "kvision.desktop" DESTINATION "/usr/share/applications")
    install(DIRECTORY "src/hikvision_sdk/lib/" DESTINATION "${CMAKE_INSTALL_LIBDIR}/kvision")
endif()
