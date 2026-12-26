include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/prebuilts.cmake")

# Explicit CMake cache arguments take precedence for feature flags.
set(PP_BUILD_USE_OPENVPN ON CACHE BOOL "Enable OpenVPN")
set(PP_BUILD_USE_WIREGUARD ON CACHE BOOL "Enable WireGuard")
set(PP_BUILD_USE_OPENSSL ON CACHE BOOL "Enable OpenSSL")
set(PP_BUILD_USE_MBEDTLS ON CACHE BOOL "Enable MbedTLS")
