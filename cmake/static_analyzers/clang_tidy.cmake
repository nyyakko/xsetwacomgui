function(enable_clang_tidy PROJECT)
    find_program(CLANGTIDY clang-tidy)

    if (NOT CLANGTIDY)
        message(WARNING "[${PROJECT}] Couldn't find a valid ``clang-tidy`` installation.")
        return()
    endif()

    if (NOT CMAKE_CXX_COMPILER_ID MATCHES ".*Clang")
        get_target_property(TARGET_PCH ${PROJECT} INTERFACE_PRECOMPILE_HEADERS)

        if("${TARGET_PCH}" STREQUAL "TARGET_PCH-NOTFOUND")
            get_target_property(TARGET_PCH ${PROJECT} PRECOMPILE_HEADERS)
        endif()

        if(NOT ("${TARGET_PCH}" STREQUAL "TARGET_PCH-NOTFOUND"))
            message(SEND_ERROR "clang-tidy cannot be enabled with non-clang compiler and PCH, clang-tidy fails to handle gcc's PCH file")
        endif()
    endif()

    set_target_properties(${PROJECT} PROPERTIES CXX_CLANG_TIDY "clang-tidy")
endfunction()
