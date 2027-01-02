add_executable(passepartout-tunnel tunnel.c)
target_link_partout_runtime(passepartout-tunnel)

install(TARGETS passepartout-tunnel RUNTIME DESTINATION .)
