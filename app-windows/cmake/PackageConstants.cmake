# Escape presentation/identity strings for the XML manifest.
foreach(name IN ITEMS DISPLAY_NAME TUNNEL_NAME PACKAGE_DESCRIPTION PACKAGE_NAME APPLICATION_ID
        PACKAGE_PUBLISHER_DISPLAY_NAME TUNNEL_TASK PACKAGE_LOGO PACKAGE_PUBLISHER)
    set(value "${PASSEPARTOUT_${name}}")
    string(REPLACE "&" "&amp;" value "${value}")
    string(REPLACE "<" "&lt;" value "${value}")
    string(REPLACE "\"" "&quot;" value "${value}")
    set(PASSEPARTOUT_${name}_XML "${value}")
endforeach()

# Escape strings for the generated C++ headers.
foreach(name IN ITEMS NAME LOGS_DIRECTORY TUNNEL_TASK)
    set(value "${PASSEPARTOUT_${name}}")
    string(REPLACE "\\" "\\\\" value "${value}")
    string(REPLACE "\"" "\\\"" value "${value}")
    set(PASSEPARTOUT_${name}_CPP "${value}")
endforeach()
