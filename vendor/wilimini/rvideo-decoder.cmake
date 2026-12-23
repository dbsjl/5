# Optional WiliMini decoder build for RVideo.
# First milestone: compile the SC-only fallback against WiliMini's exact patched
# FFmpeg. The ME bridge and RuTube byte-source/presenter adapters are separate
# integration stages; this target is not enabled as the playback backend yet.
include(ExternalProject)

set(RVIDEO_WILIMINI_ROOT "${CMAKE_CURRENT_LIST_DIR}")
set(RVIDEO_WILIMINI_BUILD "${CMAKE_CURRENT_BINARY_DIR}/wilimini")
set(RVIDEO_WILIMINI_FFMPEG_SOURCE "${RVIDEO_WILIMINI_BUILD}/ffmpeg-source")
set(RVIDEO_WILIMINI_FFMPEG_BUILD "${RVIDEO_WILIMINI_BUILD}/ffmpeg-build")
set(RVIDEO_WILIMINI_FFMPEG_PREFIX "${RVIDEO_WILIMINI_BUILD}/ffmpeg-install")
set(RVIDEO_WILIMINI_FFMPEG_REVISION "b1a4534186ca51b0457579fc05a5739eb2cc45cd")
set(BILI_BUILD_VERSION "rvideo-wilimini-port")
string(TIMESTAMP BILI_BUILD_UTC "%Y-%m-%dT%H:%M:%SZ" UTC)
file(MAKE_DIRECTORY "${RVIDEO_WILIMINI_BUILD}/generated")
configure_file("${RVIDEO_WILIMINI_ROOT}/cmake/build_diagnostics.h.in"
    "${RVIDEO_WILIMINI_BUILD}/generated/build_diagnostics.h" @ONLY)
set(RVIDEO_WILIMINI_FFMPEG_SHA256 "ba1ecdb61b542ac3a1285c5cf3543b7f76d77c1f513070d6a4c7b3c977a77f18")

find_program(RVIDEO_PSP_GCC psp-gcc REQUIRED)
find_program(RVIDEO_PSP_AR psp-ar REQUIRED)
find_program(RVIDEO_PSP_RANLIB psp-ranlib REQUIRED)

set(_patch_root "${RVIDEO_WILIMINI_ROOT}/patches")
set(_patch_cmd
    "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0001-psp-sampled-h264-profile.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg-psp-tx-tables.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0002-psp-cabac-movn.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0003-psp-approximate-reconstruction.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0004-psp-me-frame-pipeline.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0005-psp-mov-prune-consumed-fragments.patch"
    COMMAND "${CMAKE_COMMAND}" -E chdir "<SOURCE_DIR>" patch -p1 --forward -i "${_patch_root}/ffmpeg/0007-psp-sc-cabac-and-cache-opt.patch")

ExternalProject_Add(rvideo_wilimini_ffmpeg
    URL "https://codeload.github.com/FFmpeg/FFmpeg/tar.gz/${RVIDEO_WILIMINI_FFMPEG_REVISION}"
    URL_HASH "SHA256=${RVIDEO_WILIMINI_FFMPEG_SHA256}"
    DOWNLOAD_NAME "wilimini-ffmpeg-${RVIDEO_WILIMINI_FFMPEG_REVISION}.tar.gz"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    DOWNLOAD_DIR "${RVIDEO_WILIMINI_BUILD}/downloads"
    SOURCE_DIR "${RVIDEO_WILIMINI_FFMPEG_SOURCE}"
    BINARY_DIR "${RVIDEO_WILIMINI_FFMPEG_BUILD}"
    PATCH_COMMAND ${_patch_cmd}
    CONFIGURE_COMMAND <SOURCE_DIR>/configure
        --prefix=${RVIDEO_WILIMINI_FFMPEG_PREFIX}
        --enable-cross-compile --target-os=none --arch=mips --cpu=allegrex
        --cross-prefix=psp- --disable-asm --disable-autodetect
        --disable-programs --disable-doc --disable-debug --disable-network
        --disable-avdevice --disable-avfilter --disable-postproc
        --disable-swscale --disable-swresample --disable-pthreads
        --disable-everything --enable-decoder=h264,aac --enable-parser=h264
        --enable-demuxer=mov,flv,mpegts --enable-protocol=file
        "--extra-cflags=-O3 -G0 -Wno-error=incompatible-pointer-types -DPSP_CABAC_MOVN=1"
        --extra-ldflags=-G0 --pkg-config=/usr/bin/false
    BUILD_COMMAND "${CMAKE_MAKE_PROGRAM}" -j4
    INSTALL_COMMAND "${CMAKE_MAKE_PROGRAM}" install
    BUILD_BYPRODUCTS
        "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavformat.a"
        "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavcodec.a"
        "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavutil.a")

add_custom_target(rvideo_wilimini_dependencies DEPENDS rvideo_wilimini_ffmpeg)

add_library(rvideo_wilimini_decoder STATIC
    "${RVIDEO_WILIMINI_ROOT}/decoder/src/player.c"
    "${RVIDEO_WILIMINI_ROOT}/decoder/src/vfpu_dsp.c"
    "${RVIDEO_WILIMINI_ROOT}/decoder/src/audio_vfpu.c"
    "${RVIDEO_WILIMINI_ROOT}/platform/src/psp_device.c"
    "${RVIDEO_WILIMINI_ROOT}/platform/src/wili_log.c"
    "${RVIDEO_WILIMINI_ROOT}/platform/src/wili_log_sink.c")
target_compile_definitions(rvideo_wilimini_decoder PRIVATE
    _POSIX_C_SOURCE=200809L
    PSP_BUILD_ID=\"${BILI_BUILD_VERSION}\"
    PSP_AUDIO_ADAPTIVE=1 PSP_AUDIO_VIDEO_LEAD_US=800000
    PSP_INTEGER_UNALIGNED_COPY=0 PSP_UNROLLED_AVG=0
    PSP_ME_PIPELINE=0 PSP_SKIP_FRAME=8
    PSP_SKIP_LOOP_FILTER=48 PSP_PACKED_CHROMA=1
    BILI_PPSSPP_SCE_MPEG=0 BILI_EXTENDED_FEATURES=1)
target_include_directories(rvideo_wilimini_decoder PRIVATE
    "${RVIDEO_WILIMINI_BUILD}/generated"
    "${RVIDEO_WILIMINI_ROOT}/platform/include"
    "${RVIDEO_WILIMINI_ROOT}/decoder/include"
    "${RVIDEO_WILIMINI_ROOT}/decoder/src"
    "${RVIDEO_WILIMINI_FFMPEG_SOURCE}/libavcodec"
    "${RVIDEO_WILIMINI_FFMPEG_SOURCE}/libavutil"
    "${RVIDEO_WILIMINI_FFMPEG_SOURCE}"
    "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/include")
target_link_libraries(rvideo_wilimini_decoder PUBLIC
    "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavformat.a"
    "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavcodec.a"
    "${RVIDEO_WILIMINI_FFMPEG_PREFIX}/lib/libavutil.a"
    m pspaudio pspdisplay pspge pspctrl pspkernel)
add_dependencies(rvideo_wilimini_decoder rvideo_wilimini_dependencies)
