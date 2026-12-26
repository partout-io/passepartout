set(_prebuilts_file "${CMAKE_CURRENT_LIST_DIR}/../.prebuilts-version")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_prebuilts_file}")
file(READ "${_prebuilts_file}" _prebuilts_version)
string(STRIP "${_prebuilts_version}" _prebuilts_version)
if(NOT _prebuilts_version MATCHES
   "^[0-9A-Za-z][0-9A-Za-z._+-]*$")
    message(FATAL_ERROR
        "Invalid Passepartout prebuilts version: '${_prebuilts_version}'")
endif()

set(PASSEPARTOUT_PREBUILTS_URL
    "https://github.com/partout-io/prebuilts/releases/download/${_prebuilts_version}")
set(PP_BUILD_VENDOR_PREBUILT_URL "${PASSEPARTOUT_PREBUILTS_URL}")
