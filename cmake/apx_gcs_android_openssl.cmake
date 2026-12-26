# OpenSSL is not a part of Qt for Android: without its libraries in the package the
# application has no TLS (maps, updates, plugins from GitHub). The libraries built for
# Android are those of https://github.com/KDAB/android_openssl
#
# The two libraries of the ABI being built are downloaded at configure time, as they are
# at the commit below, and checked by their SHA256; a file already downloaded is kept.
# With APX_ANDROID_OPENSSL_DIR set to a copy of that repository the libraries are taken
# from it and nothing is downloaded.

set(APX_ANDROID_OPENSSL_DIR
    ""
    CACHE PATH "Path to a copy of the android_openssl repository"
)

set(APX_ANDROID_OPENSSL_GIT_TAG
    "b71f1470962019bd89534a2919f5925f93bc5779" # 2026-01-26, OpenSSL 3
)

# SHA256 of ssl_3/<abi>/lib<name>_3.so at that commit
set(APX_ANDROID_OPENSSL_SHA256_arm64-v8a_crypto
    "1e6c12ae0c2dadfe9d178d7f80f0ab248a1877a234066098bf5594e5205e5740"
)
set(APX_ANDROID_OPENSSL_SHA256_arm64-v8a_ssl
    "01d2bd0baac626efd3309f35f99c4b826dd9b885a7e4d14d5b12b3603d3a407f"
)
set(APX_ANDROID_OPENSSL_SHA256_armeabi-v7a_crypto
    "a9d5352e52600e1c1c05d12e3112a479af7a2a3287760e3fcde432a423266b19"
)
set(APX_ANDROID_OPENSSL_SHA256_armeabi-v7a_ssl
    "a1a9fda0b13d93a30cf103f993c080eafc6e1dee249e1a29d68cd7616dc052a4"
)
set(APX_ANDROID_OPENSSL_SHA256_x86_64_crypto
    "bc4bdd31835659e639c2dc8f0a722342f51230074c23ee3dd6d1fa2353d72db1"
)
set(APX_ANDROID_OPENSSL_SHA256_x86_64_ssl
    "2af32571317adf90fb7a007756a17dd15cd2469da9ebbd4e973883f8753369c1"
)
set(APX_ANDROID_OPENSSL_SHA256_x86_crypto
    "420507adf9896267252d93e6bbf5eae5d8555a7693c026019980babf51065f3d"
)
set(APX_ANDROID_OPENSSL_SHA256_x86_ssl
    "5ed7b9c925755af7a0e163b244c535d283869270e55c77777d1cec7cfcfe88d3"
)

# puts the OpenSSL libraries into the package of the target
function(apx_android_openssl target)
    if(APX_ANDROID_OPENSSL_DIR)
        set(dir "${APX_ANDROID_OPENSSL_DIR}/ssl_3/${ANDROID_ABI}")
        message(STATUS "OpenSSL: ${dir}")
    else()
        set(dir "${CMAKE_BINARY_DIR}/_deps/android_openssl/ssl_3/${ANDROID_ABI}")
        set(url
            "https://raw.githubusercontent.com/KDAB/android_openssl/${APX_ANDROID_OPENSSL_GIT_TAG}/ssl_3/${ANDROID_ABI}"
        )
        message(STATUS "OpenSSL: ${url}")

        foreach(lib crypto ssl)
            set(sha256 "${APX_ANDROID_OPENSSL_SHA256_${ANDROID_ABI}_${lib}}")
            if(NOT sha256)
                message(
                    FATAL_ERROR
                        "OpenSSL: no checksum for the ABI ${ANDROID_ABI}, set APX_ANDROID_OPENSSL_DIR"
                )
            endif()
            file(
                DOWNLOAD "${url}/lib${lib}_3.so" "${dir}/lib${lib}_3.so"
                EXPECTED_HASH SHA256=${sha256}
                TLS_VERIFY ON
                STATUS status
            )
            list(GET status 0 code)
            if(NOT code EQUAL 0)
                message(
                    FATAL_ERROR
                        "OpenSSL: lib${lib}_3.so is not downloaded (${status}), set APX_ANDROID_OPENSSL_DIR to build with no connection"
                )
            endif()
        endforeach()
    endif()

    foreach(lib crypto ssl)
        if(NOT EXISTS "${dir}/lib${lib}_3.so")
            message(FATAL_ERROR "OpenSSL: ${dir}/lib${lib}_3.so is not found")
        endif()
        set_property(
            TARGET ${target}
            APPEND
            PROPERTY QT_ANDROID_EXTRA_LIBS "${dir}/lib${lib}_3.so"
        )
    endforeach()
endfunction()
