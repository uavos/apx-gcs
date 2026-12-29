set(target ${PROJECT_NAME})

set(SRCS "*.[ch]*;qml")
apx_glob_srcs(SRCS)

qt_add_executable(${target} ${SRCS})

if(ANDROID)
    set(android_package_dir "${CMAKE_CURRENT_BINARY_DIR}/android-package")

    file(MAKE_DIRECTORY "${android_package_dir}/assets/data")

    file(COPY "${APX_RESOURCES_DIR}/"
        DESTINATION "${android_package_dir}/assets/data"
        PATTERN "android" EXCLUDE
    )

    # own manifest: the Qt template with the screen locked to landscape
    configure_file(
        "${APX_RESOURCES_DIR}/android/AndroidManifest.xml"
        "${android_package_dir}/AndroidManifest.xml" COPYONLY
    )

    set_target_properties(${target} PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${android_package_dir}"
    )
    # Android takes a package as an update by its version code, which must grow with the
    # version: 11.2.34 is 11002034
    math(
        EXPR
        android_version_code
        "${PROJECT_VERSION_MAJOR} * 1000000 + ${PROJECT_VERSION_MINOR} * 1000 + ${PROJECT_VERSION_PATCH}"
    )

    set_target_properties(
        ${target}
        PROPERTIES QT_ANDROID_PACKAGE_NAME "com.uavos.apx.gcs"
                   QT_ANDROID_APP_NAME "APX Ground Control"
                   QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
                   QT_ANDROID_VERSION_CODE "${android_version_code}"
                   # the libraries are extracted to the native library folder as the
                   # package is installed: the plugins are found there by file names
                   QT_ANDROID_LEGACY_PACKAGING ON
                   # plugins keep their QML in own sources: scan them too, so that
                   # the QML modules they import get into the APK
                   QT_QML_ROOT_PATH "${CMAKE_SOURCE_DIR}/src"
    )

    # androiddeployqt does not discover the Qt dependencies of libraries listed
    # only in QT_ANDROID_EXTRA_LIBS. Make the plugin-only modules visible from
    # the application target so they are deployed into the APK as well.
    target_link_libraries(
        ${target}
        PRIVATE Qt6::Concurrent Qt6::Location Qt6::Multimedia Qt6::PrintSupport
                Qt6::QuickWidgets Qt6::TextToSpeech
    )

    # Built-in APX plugins are loaded dynamically, so explicitly put them into the APK.
    get_property(apx_android_plugins GLOBAL PROPERTY APX_PLUGINS)
    foreach(plugin IN LISTS apx_android_plugins)
        add_dependencies(${target} ${plugin})
        set_property(TARGET ${target} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "$<TARGET_FILE:${plugin}>")
    endforeach()
endif()

apx_qrc(${target} BASE "qml" SRCS "**")

# shaders
find_package(Qt6 COMPONENTS ShaderTools)
qt6_add_shaders(${target} "shaders" PREFIX "/" FILES "shaders/vignette.frag")

# dependencies

set(DEPENDS lib.ApxGcs)

foreach(dep ${DEPENDS})
    if(NOT TARGET ${dep})
        apx_use_module(${dep})
    endif()
    target_link_libraries(${target} PRIVATE ${dep})
endforeach()

# install
apx_install(${target})

if(APPLE)
    set(MACOSX_BUNDLE_BUNDLE_NAME ${PROJECT_DESCRIPTION})
    set(MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION})
    set(MACOSX_BUNDLE_COPYRIGHT ${APX_COPYRIGHT})
    set(MACOSX_BUNDLE_GUI_IDENTIFIER com.uavos.apx.${target})
    set(MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
    set(MACOSX_BUNDLE_EXECUTABLE_NAME ${target})
    set(MACOSX_BUNDLE_ICON_FILE /icons/uavos-logo.icns)
    configure_file(${APX_RESOURCES_DIR}/macos/Info.plist.in Info.plist)
    cmake_policy(SET CMP0177 NEW)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/Info.plist DESTINATION ${APX_INSTALL_BIN_DIR}/..)

    # Darwin permission plugins are static and normally linked by qt_add_executable
    # finalization, which is not used here - link the used ones explicitly
    target_link_libraries(${target} PRIVATE Qt6::QDarwinBluetoothPermissionPlugin
                                            Qt6::QDarwinBluetoothPermissionPlugin_init
                                            Qt6::QDarwinCameraPermissionPlugin
                                            Qt6::QDarwinCameraPermissionPlugin_init)

    # the camera OS permission request code is a separate object in the plugin archive,
    # pulled in by qt_add_executable finalization via an undefined-symbol reference -
    # without it the plugin can only check the permission, every request is denied
    target_link_options(${target} PRIVATE "LINKER:-u,_QDarwinCameraPermissionRequest")

    # embed Info.plist into the bare executable - permission usage descriptions
    # must be readable when running from the build tree without an app bundle
    target_link_options(${target}
                        PRIVATE "LINKER:-sectcreate,__TEXT,__info_plist,${CMAKE_CURRENT_BINARY_DIR}/Info.plist")
    set_target_properties(${target} PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/Info.plist)
    apx_install_res(${APX_RESOURCES_DIR} icons/*.icns)

    apx_metadata(app.icon ${MACOSX_BUNDLE_ICON_FILE})

elseif(UNIX AND NOT APPLE)

    set(SRCS ${APX_RESOURCES_DIR}/linux/**)
    apx_glob_srcs(SRCS)

    foreach(src ${SRCS})
        file(RELATIVE_PATH dir ${APX_RESOURCES_DIR}/linux ${CMAKE_CURRENT_SOURCE_DIR}/${src})
        get_filename_component(dir ${dir} DIRECTORY)
        install(FILES ${src} DESTINATION ${APX_INSTALL_APP_DIR}/${dir})
    endforeach()

elseif(WIN32)
    message(WARNING "Not implemented")
endif()

if(ANDROID)
    # OpenSSL is not a part of Qt for Android
    include(apx_gcs_android_openssl)
    apx_android_openssl(${target})
endif()
