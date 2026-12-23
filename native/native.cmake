# RVideo PSP native targets. Reuses the pinned Tilefinch runtime and
# replaces the upstream YouTube UI with the Russian RuTube client.
set(KOMI_NATIVE_DIR "${CMAKE_CURRENT_LIST_DIR}/../vendor/komi-tube/native")
set(RVIDEO_APP_DIR "${CMAKE_CURRENT_LIST_DIR}/app")
set(RVIDEO_RUTUBE_DIR "${CMAKE_CURRENT_LIST_DIR}/rutube")
set(RVIDEO_WILIMINI_ROOT "${CMAKE_CURRENT_LIST_DIR}/../vendor/wilimini")

if(NOT PSP OR NOT PSP_BROWSER_LIBCURL_TRANSPORT OR PSP_BROWSER_CURL_STUB)
    return()
endif()

set(KOMI_RUNTIME_SOURCES
    "${KOMI_NATIVE_DIR}/common/komi_runtime.c"
    "${KOMI_NATIVE_DIR}/common/psp_log_enabled.c"
    src/psp_media_buffering.c
    src/psp_media_open.c
    src/psp_media_hls.c
    src/psp_hls_gzip.c
    src/psp_media_present_session.c
    src/psp_media_seek.c
    src/psp_media_session.c
    src/psp_media_telemetry.c
    src/psp_swdec_component.c
    src/psp_network.c
    src/psp_time.c
    src/psp_atomic_shims.c)

function(rvideo_program name title)
    cmake_parse_arguments(ARG "" "" "SOURCES;FILES" ${ARGN})
    set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    file(MAKE_DIRECTORY "${out}")
    foreach(kind elf prx)
        set(target ${name}-${kind})
        add_executable(${target} ${KOMI_RUNTIME_SOURCES} ${ARG_SOURCES}
            "${RVIDEO_WILIMINI_ROOT}/client/ge_yuv_renderer.cpp")
        set_target_properties(${target} PROPERTIES
            OUTPUT_NAME ${name}-${kind}.elf
            RUNTIME_OUTPUT_DIRECTORY "${out}")
        target_include_directories(${target} PRIVATE
            src "${KOMI_NATIVE_DIR}/common" "${KOMI_NATIVE_DIR}/app"
            "${RVIDEO_APP_DIR}" "${RVIDEO_RUTUBE_DIR}"
            "${RVIDEO_WILIMINI_ROOT}/decoder/include"
            "${RVIDEO_WILIMINI_ROOT}/client")
        target_compile_definitions(${target} PRIVATE
            TILEFINCH_PSP_LIVE_NETWORK=1 TILEFINCH_PSP_LOG_IMPLEMENTATION=1)
        target_link_options(${target} PRIVATE
            "LINKER:--wrap=printf" "LINKER:--wrap=memalign")
        target_link_libraries(${target} PRIVATE
            tilefinch_core tilefinch_psp_ui tilefinch_psp_display
            tilefinch_psp_media_scale tilefinch_psp_media_present
            tilefinch_psp_app_support ${TILEFINCH_PSP_TRANSPORT_LIBRARIES}
            "-Wl,--whole-archive"
            pspnet pspnet_inet pspnet_apctl pspnet_resolver pspwlan psputility
            "-Wl,--no-whole-archive"
            m pspdisplay pspge pspctrl pspgu pspdmac psppower
            pspaudiocodec pspaudio psputility)
        if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.31")
            set_property(TARGET ${target} PROPERTY
                LINK_LIBRARIES_STRATEGY REORDER_MINIMALLY)
        endif()
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS
            "${PSP_BROWSER_GC_KEEP_SCRIPT}")
    endforeach()
    target_link_options(${name}-prx PRIVATE
        "-specs=${PSPDEV}/psp/sdk/lib/prxspecs"
        "LINKER:-q" "LINKER:-T,${PSPDEV}/psp/sdk/lib/linkfile.prx"
        "${PSPDEV}/psp/sdk/lib/prxexports.o")
    set(copies COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${PSP_BROWSER_PSP_CA_BUNDLE}" "${out}/roots.pem")
    foreach(pair IN LISTS ARG_FILES)
        string(REPLACE "=" ";" parts "${pair}")
        list(GET parts 0 dest)
        list(GET parts 1 source)
        get_filename_component(dest_dir "${out}/${dest}" DIRECTORY)
        list(APPEND copies COMMAND ${CMAKE_COMMAND} -E make_directory "${dest_dir}"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${source}" "${out}/${dest}")
    endforeach()
    add_custom_command(TARGET ${name}-prx POST_BUILD
        COMMAND "${PSPDEV}/bin/psp-fixup-imports" "${out}/${name}-prx.elf"
        COMMAND "${PSPDEV}/bin/psp-prxgen" "${out}/${name}-prx.elf" "${out}/${name}.prx"
        ${copies} COMMENT "Generating ${name}.prx for PSPLink")
    add_custom_command(TARGET ${name}-elf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy "${out}/${name}-elf.elf" "${out}/${name}-elf.elf.unstripped"
        COMMAND "${PSPDEV}/bin/psp-strip" "${out}/${name}-elf.elf"
        COMMENT "Stripping ${name}")
    create_pbp_file(TARGET ${name}-elf TITLE "${title}" OUTPUT_DIR "${out}")
endfunction()

rvideo_program(rvideo "RVideo — RuTube"
    SOURCES
        "${RVIDEO_APP_DIR}/main.c"
        "${RVIDEO_APP_DIR}/wilimini_presenter.cpp"
        "${RVIDEO_APP_DIR}/psp_timespec_get.c"
        "${RVIDEO_APP_DIR}/ui.c"
        "${KOMI_NATIVE_DIR}/app/osk.c"
        "${RVIDEO_RUTUBE_DIR}/rutube.c"
        "${RVIDEO_RUTUBE_DIR}/hls_manifest.c"
        "${RVIDEO_RUTUBE_DIR}/hls_byte_layout.c"
        "${RVIDEO_RUTUBE_DIR}/hls_byte_source.c"
        "${RVIDEO_RUTUBE_DIR}/hls_http_range.c"
        "${RVIDEO_RUTUBE_DIR}/hls_range_transfer.c"
        "${RVIDEO_RUTUBE_DIR}/hls_range_request.c"
        "${RVIDEO_RUTUBE_DIR}/hls_range_tilefinch.c"
        "${RVIDEO_RUTUBE_DIR}/hls_tilefinch_source.c"
    FILES
        "fonts/TilefinchSans-Regular.ttf=${CMAKE_CURRENT_SOURCE_DIR}/fonts/TilefinchSans-Regular.ttf"
        "fonts/LICENSE-TilefinchSans.txt=${CMAKE_CURRENT_SOURCE_DIR}/fonts/LICENSE-TilefinchSans.txt"
        "fonts/LICENSE-Unifont.txt=${CMAKE_CURRENT_SOURCE_DIR}/fonts/LICENSE-Unifont.txt")

option(RVIDEO_BUILD_WILIMINI_DECODER "Build WiliMini PSP decoder and patched FFmpeg" ON)
if(RVIDEO_BUILD_WILIMINI_DECODER)
    include("${RVIDEO_WILIMINI_ROOT}/rvideo-decoder.cmake")
    foreach(target rvideo-prx rvideo-elf)
        target_link_libraries(${target} PRIVATE rvideo_wilimini_decoder)
    endforeach()
endif()
