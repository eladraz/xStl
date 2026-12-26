# Call after add_executable. A trusted console worker calls
# cSandboxProcess::enter() before reading any application input.
set(_xstl_sandbox_templates "${CMAKE_CURRENT_LIST_DIR}")
function(xstl_configure_sandbox_worker worker_target worker_id)
    if(APPLE)
        if(NOT worker_id MATCHES "^[A-Za-z0-9.-]+$")
            message(FATAL_ERROR "Use a unique reverse-DNS identifier for the worker")
        endif()
        set(plist "${CMAKE_CURRENT_BINARY_DIR}/${worker_target}-Info.plist")
        set(entitlements "${_xstl_sandbox_templates}/sandbox.entitlements")
        configure_file("${_xstl_sandbox_templates}/sandboxWorker.plist.in" "${plist}" @ONLY)
        set_property(TARGET ${worker_target} APPEND PROPERTY LINK_DEPENDS "${entitlements}" "${plist}")
        set_property(TARGET ${worker_target} APPEND_STRING PROPERTY LINK_FLAGS
            " -Wl,-dead_strip_dylibs -Wl,-sectcreate,__TEXT,__info_plist,\"${plist}\"")
        # Development builds use ad hoc signing. Packagers supply their own identity.
        if(NOT XSTL_SANDBOX_SIGN_IDENTITY)
            set(XSTL_SANDBOX_SIGN_IDENTITY "-")
        endif()
        add_custom_command(TARGET ${worker_target} POST_BUILD
            COMMAND /usr/bin/codesign --force --sign "${XSTL_SANDBOX_SIGN_IDENTITY}" --options runtime
                --identifier "${worker_id}" --entitlements "${entitlements}" "$<TARGET_FILE:${worker_target}>"
            VERBATIM)
    endif()
endfunction()
