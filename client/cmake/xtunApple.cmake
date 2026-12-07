set(XTUN_APPLE_VERSION 0.0.2-rc5)
set(XTUN_APPLE_SHA256 d2bed9715bbd050f47a8a876656dc2588a78dbb6c5c85c09aec970b8b0129b13)
set(XTUN_APPLE_DIR ${CMAKE_BINARY_DIR}/xtun-apple/${XTUN_APPLE_VERSION})
set(XTUN_APPLE_XCFRAMEWORK ${XTUN_APPLE_DIR}/Xtun.xcframework)

if(NOT EXISTS ${XTUN_APPLE_XCFRAMEWORK})
    file(DOWNLOAD
        https://github.com/amnezia-vpn/xtun-swift/releases/download/${XTUN_APPLE_VERSION}/Xtun.xcframework.zip
        ${XTUN_APPLE_DIR}/Xtun.xcframework.zip
        EXPECTED_HASH SHA256=${XTUN_APPLE_SHA256}
        STATUS XTUN_APPLE_DOWNLOAD_STATUS
    )
    list(GET XTUN_APPLE_DOWNLOAD_STATUS 0 XTUN_APPLE_DOWNLOAD_CODE)
    if(NOT XTUN_APPLE_DOWNLOAD_CODE EQUAL 0)
        message(FATAL_ERROR "Failed to download Xtun.xcframework: ${XTUN_APPLE_DOWNLOAD_STATUS}")
    endif()
    file(ARCHIVE_EXTRACT INPUT ${XTUN_APPLE_DIR}/Xtun.xcframework.zip DESTINATION ${XTUN_APPLE_DIR})
endif()
