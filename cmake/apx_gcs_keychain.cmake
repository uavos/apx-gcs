# Secrets of the application (API keys, access tokens) are kept in the keychain of the system
# with QtKeychain (https://github.com/frankosterfeld/qtkeychain, BSD license):
#
# * macOS: Keychain
# * Linux: Secret Service (GNOME Keyring, KWallet), libsecret-1-dev is required to build
#
# The library is fetched at configure time, built as a static library and linked to the target.
# There is no other storage: with APX_KEYCHAIN=OFF, or where the system has no keychain
# service, secrets are not kept after the application exits.

option(APX_KEYCHAIN "Keep secrets in the system keychain (QtKeychain)" ON)

set(APX_KEYCHAIN_GIT_TAG
    "e86bc3cbb50b172be61ed857803a372412b6ad85" # 0.18.0
)

function(apx_keychain target)
    if(NOT APX_KEYCHAIN)
        message(STATUS "Keychain: disabled, secrets are not kept")
        return()
    endif()

    if(NOT TARGET qt6keychain)
        # options of the library, for its directory only
        set(BUILD_SHARED_LIBS OFF)
        set(BUILD_TRANSLATIONS OFF)
        set(BUILD_TEST_APPLICATION OFF)
        set(BUILD_TESTING OFF)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)

        if(UNIX AND NOT APPLE AND NOT ANDROID)
            find_package(PkgConfig QUIET)
            if(PkgConfig_FOUND)
                pkg_check_modules(APX_LIBSECRET QUIET libsecret-1>=0.18.0)
            endif()
            if(APX_LIBSECRET_FOUND)
                set(LIBSECRET_SUPPORT ON)
            else()
                set(LIBSECRET_SUPPORT OFF)
                message(
                    WARNING
                        "Keychain: libsecret-1-dev not found, GNOME Keyring will not be used and secrets will not be kept"
                )
            endif()
        endif()

        include(FetchContent)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.28")
            # not built unless used, and nothing of it installed
            FetchContent_Declare(
                qtkeychain
                GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
                GIT_TAG ${APX_KEYCHAIN_GIT_TAG}
                EXCLUDE_FROM_ALL
            )
            FetchContent_MakeAvailable(qtkeychain)
        else()
            FetchContent_Declare(
                qtkeychain
                GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
                GIT_TAG ${APX_KEYCHAIN_GIT_TAG}
            )
            FetchContent_GetProperties(qtkeychain)
            if(NOT qtkeychain_POPULATED)
                FetchContent_Populate(qtkeychain)
                add_subdirectory(${qtkeychain_SOURCE_DIR} ${qtkeychain_BINARY_DIR} EXCLUDE_FROM_ALL)
            endif()
        endif()
    endif()

    target_link_libraries(${target} PRIVATE qt6keychain)
    if(NOT ANDROID AND APX_LIBSECRET_LIBRARY_DIRS)
        # libsecret out of the linker's own paths
        target_link_directories(${target} PRIVATE ${APX_LIBSECRET_LIBRARY_DIRS})
    endif()
    target_compile_definitions(${target} PRIVATE APX_KEYCHAIN)
    message(STATUS "Keychain: QtKeychain ${APX_KEYCHAIN_GIT_TAG}")
endfunction()
