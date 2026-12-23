# The pinned Tilefinch runtime is built with our native C/C++ app.
# Enable C++ before native.cmake registers the GE renderer and WiliMini presenter.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
include("${CMAKE_CURRENT_LIST_DIR}/native/native.cmake")

# Put PSP SDK import archives in a final interface target. CMake expands its
# interface after dependencies of the Tilefinch and WiliMini static libraries,
# which keeps PRX import stubs at the end of the link line for PSPLink fixup.
if(NOT TARGET rvideo_psp_sdk_tail)
    add_library(rvideo_psp_sdk_tail INTERFACE)
    target_link_libraries(rvideo_psp_sdk_tail INTERFACE
        "-Wl,--whole-archive"
        pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan psputility
        "-Wl,--no-whole-archive"
        m pspdisplay pspge pspctrl pspgu pspdmac psppower
        pspaudiocodec pspaudio psputility)
endif()

set(_rvideo_psp_sdk_libs
    pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan psputility
    m pspdisplay pspge pspctrl pspgu pspdmac psppower
    pspaudiocodec pspaudio
    "-Wl,--whole-archive" "-Wl,--no-whole-archive")
foreach(_target rvideo-prx rvideo-elf)
    get_target_property(_rvideo_links ${_target} LINK_LIBRARIES)
    set(_rvideo_filtered_links)
    foreach(_link IN LISTS _rvideo_links)
        if(_link IN_LIST _rvideo_psp_sdk_libs)
            continue()
        endif()
        list(APPEND _rvideo_filtered_links "${_link}")
    endforeach()
    list(APPEND _rvideo_filtered_links rvideo_psp_sdk_tail)
    set_property(TARGET ${_target} PROPERTY
        LINK_LIBRARIES "${_rvideo_filtered_links}")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.31")
        set_property(TARGET ${_target} PROPERTY
            LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY)
    endif()
endforeach()
