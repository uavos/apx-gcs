set(APX_DEPLOY_DIR ${CMAKE_CURRENT_BINARY_DIR}/deploy)

if(ANDROID)
    # Qt creates the APK/AAB targets itself (apk and aab).

    # The package is signed where the environment has the key, read by androiddeployqt as
    # the package is built: QT_ANDROID_KEYSTORE_PATH, QT_ANDROID_KEYSTORE_ALIAS,
    # QT_ANDROID_KEYSTORE_STORE_PASS and QT_ANDROID_KEYSTORE_KEY_PASS. Whether to sign is
    # decided here, as the project is configured.
    if(NOT DEFINED QT_ANDROID_SIGN_APK AND NOT "$ENV{QT_ANDROID_KEYSTORE_PATH}" STREQUAL "")
        set(QT_ANDROID_SIGN_APK ON)
    endif()
    if(QT_ANDROID_SIGN_APK)
        message(STATUS "Android: the package is signed")
    elseif(CMAKE_BUILD_TYPE STREQUAL Release)
        message(
            WARNING
                "Android: QT_ANDROID_KEYSTORE_PATH is not set, the release package is not signed and can not be installed"
        )
    endif()

    # the package named as those of other platforms:
    # APX_Ground_Control-11.2.34-android-aarch64.apk
    string(REPLACE " " "_" apk_name "${PROJECT_DESCRIPTION}")
    set(apk_name "${apk_name}-${PROJECT_VERSION}-android-${CMAKE_SYSTEM_PROCESSOR}.apk")

    add_custom_target(
        deploy_package
        COMMAND ${CMAKE_COMMAND} -E rm -Rf ${APX_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${APX_DEPLOY_DIR}
        COMMAND
            ${CMAKE_COMMAND} -E copy
            "$<TARGET_PROPERTY:${PROJECT_NAME},BINARY_DIR>/android-build/${PROJECT_NAME}.apk"
            "${APX_DEPLOY_DIR}/${apk_name}"
        COMMENT "Creating APK ${apk_name}..."
        VERBATIM
    )
    # the target of Qt, created later with the application
    add_dependencies(deploy_package apk)

    return()
endif()

if(CMAKE_BUILD_TYPE STREQUAL Release)
    add_custom_target(
        deploy_bundle
        COMMAND ${CMAKE_COMMAND} -E rm -Rf ${APX_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} --build ${CMAKE_CURRENT_BINARY_DIR} --config Release
        COMMAND ${CMAKE_COMMAND} -E env --unset=DESTDIR ${CMAKE_COMMAND} --install ${CMAKE_CURRENT_BINARY_DIR} --prefix ${APX_DEPLOY_DIR} --strip
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM USES_TERMINAL
    )
else()
    set(APX_DEPLOY_BUILD_DIR ${CMAKE_CURRENT_BINARY_DIR}/release)
    add_custom_target(
        deploy_bundle
        COMMAND ${CMAKE_COMMAND} -E rm -Rf ${APX_DEPLOY_DIR}
        COMMAND ${CMAKE_COMMAND} -GNinja -B${APX_DEPLOY_BUILD_DIR} -H. -DCMAKE_BUILD_TYPE=Release
        COMMAND ${CMAKE_COMMAND} --build ${APX_DEPLOY_BUILD_DIR} --config Release
        COMMAND ${CMAKE_COMMAND} -E env --unset=DESTDIR ${CMAKE_COMMAND} --install ${APX_DEPLOY_BUILD_DIR} --prefix ${APX_DEPLOY_DIR} --strip
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        VERBATIM USES_TERMINAL
    )
endif()

if(APPLE)
    add_custom_target(
        deploy_qt
        COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/deploy_qt.py --app=${APX_DEPLOY_DIR} --meta=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.json
        COMMENT "Deploying Qt..."
        DEPENDS deploy_bundle ${PROJECT_NAME}.meta
        WORKING_DIRECTORY ${APX_DEPLOY_DIR}
        VERBATIM USES_TERMINAL
    )
elseif(UNIX AND NOT APPLE)
    add_custom_target(
        deploy_qt
        COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/deploy_qt.py --app=${APX_DEPLOY_DIR} --meta=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.json
        COMMAND ${CMAKE_COMMAND} -E env --unset=DESTDIR ${CMAKE_COMMAND} --install ${CMAKE_CURRENT_BINARY_DIR} --prefix ${APX_DEPLOY_DIR} --strip --component Plugin
        COMMENT "Deploying Qt..."
        DEPENDS deploy_bundle ${PROJECT_NAME}.meta
        WORKING_DIRECTORY ${APX_DEPLOY_DIR}
        VERBATIM USES_TERMINAL
    )
endif()

add_custom_target(
    deploy_libs
    COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/deploy_libs.py --app=${APX_DEPLOY_DIR} --meta=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.json --dist=$ENV{LIBS_DIST_DIR}
    COMMENT "Deploying libs..."
    DEPENDS deploy_qt
    WORKING_DIRECTORY ${APX_DEPLOY_DIR}
    VERBATIM USES_TERMINAL
)

add_custom_target(bundle DEPENDS deploy_libs)

if(APPLE)
    set(codesign_cmd
        codesign
        --deep
        --force
        --options
        runtime
        --entitlements 
        ${APX_RESOURCES_DIR}/macos/entitlements.plist
        --timestamp
        --sign
        $ENV{CODE_IDENTITY}
    )
    add_custom_target(
        deploy_sign
        COMMAND ${codesign_cmd} ${APX_INSTALL_DATA_DIR}/xplane/ApxSIL_Darwin_universal.xpl
        COMMAND ${codesign_cmd} ${APX_INSTALL_BIN_DIR}/gcs
        COMMAND ${codesign_cmd} ${APX_INSTALL_APP_DIR}
        COMMENT "Signing app with $ENV{CODE_IDENTITY}"
        DEPENDS deploy_libs
        WORKING_DIRECTORY ${APX_DEPLOY_DIR}
        VERBATIM USES_TERMINAL
    )

    add_custom_target(
        deploy_package
        COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/deploy_dmg.py --app=${APX_DEPLOY_DIR} --meta=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.json
        COMMENT "Creating DMG..."
        DEPENDS deploy_sign
        WORKING_DIRECTORY ${APX_DEPLOY_DIR}
        VERBATIM USES_TERMINAL
    )

elseif(UNIX AND NOT APPLE)
    add_custom_target(
        deploy_package
        COMMAND ${PYTHON_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/deploy_appimage.py --app=${APX_DEPLOY_DIR} --meta=${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.json
                --apprun=${CMAKE_CURRENT_SOURCE_DIR}/tools/deploy/AppRun.sh
        COMMENT "Creating AppImage..."
        DEPENDS deploy_libs
        WORKING_DIRECTORY ${APX_DEPLOY_DIR}
        VERBATIM USES_TERMINAL
    )

elseif(WIN32)
    message(WARNING "Not implemented")
endif()
