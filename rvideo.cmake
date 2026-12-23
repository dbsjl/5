# The pinned Tilefinch runtime is built with our native C/C++ app.
# Enable C++ before native.cmake registers the GE renderer and WiliMini presenter.
enable_language(CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
include("${CMAKE_CURRENT_LIST_DIR}/native/native.cmake")

# The decoder is added after Tilefinch's original link list. Keep every PSP SDK
# stub archive at the end so PSPLink can order/fix up PRX import stubs correctly.
set(_rvideo_psp_sdk_libs
    pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan psputility
    m pspdisplay pspge pspctrl pspgu pspdmac psppower
    pspaudiocodec pspaudio)
foreach(_target rvideo-prx rvideo-elf)
    get_target_property(_rvideo_links ${_target} LINK_LIBRARIES)
    set(_rvideo_filtered_links)
    foreach(_link IN LISTS _rvideo_links)
        if(_link STREQUAL "-Wl,--whole-archive"
           OR _link STREQUAL "-Wl,--no-whole-archive")
            continue()
        endif()
        if(_link IN_LIST _rvideo_psp_sdk_libs)
            continue()
        endif()
        list(APPEND _rvideo_filtered_links "${_link}")
    endforeach()
    list(APPEND _rvideo_filtered_links
        "-Wl,--whole-archive"
        pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan psputility
        "-Wl,--no-whole-archive"
        m pspdisplay pspge pspctrl pspgu pspdmac psppower
        pspaudiocodec pspaudio psputility)
    set_property(TARGET ${_target} PROPERTY
        LINK_LIBRARIES "${_rvideo_filtered_links}")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.31")
        set_property(TARGET ${_target} PROPERTY
            LINK_LIBRARIES_STRATEGY REORDER_FREELY)
    endif()
endforeach()
