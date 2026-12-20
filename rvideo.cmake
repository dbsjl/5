# Optional build overlay for the pinned komi-tube native PSP app.
# Pass -DKOMI_EXTRA_CMAKE=/absolute/path/to/rvideo.cmake to the engine's
# CMake configure step. This compiles the VK provider into the native app;
# it does NOT yet wire the provider into the app's screen flow.
set(RVIDEO_PROVIDER_DIR "${CMAKE_CURRENT_LIST_DIR}/native/vk")
foreach(_target komi-app-elf komi-app-prx)
    if(TARGET ${_target})
        target_sources(${_target} PRIVATE
            "${RVIDEO_PROVIDER_DIR}/vk_api.c"
            "${RVIDEO_PROVIDER_DIR}/vk_json.c"
            "${RVIDEO_PROVIDER_DIR}/vk_search.c"
            "${RVIDEO_PROVIDER_DIR}/vk_job.c"
            "${RVIDEO_PROVIDER_DIR}/vk_token.c")
        target_include_directories(${_target} PRIVATE
            "${RVIDEO_PROVIDER_DIR}")
    endif()
endforeach()
