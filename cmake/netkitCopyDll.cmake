function(netkit_copy_dll target)
    if (NOT WIN32)
        return()
    endif()

    set(netkit_target netkit::netkit)
    if (NOT TARGET ${netkit_target})
        set(netkit_target netkit)
    endif()

    get_target_property(netkit_type ${netkit_target} TYPE)
    if (NOT netkit_type STREQUAL "SHARED_LIBRARY")
        return()
    endif()

    add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:${netkit_target}>"
            "$<TARGET_FILE_DIR:${target}>"
            VERBATIM
    )
endfunction()