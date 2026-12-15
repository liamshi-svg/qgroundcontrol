# ============================================================================
# BundleCjkFont.cmake
# Ships a CJK fallback font in the AppImage, for hosts that have none installed
# ============================================================================

include_guard(GLOBAL)

include("${CMAKE_CURRENT_LIST_DIR}/../modules/Download.cmake")

# notofonts/noto-cjk at the Sans2.004 release. The commit and digests pin the reviewed files.
set(_qgc_cjk_font_url "https://raw.githubusercontent.com/notofonts/noto-cjk/523d033d6cb47f4a80c58a35753646f5c3608a78")

# qgc_bundle_cjk_font(<download_dir> <appdir_usr_path>)
# Installs Noto Sans CJK TC and its SIL Open Font License where QGCApplication looks for them, relative to the
# executable: <appdir_usr_path>/share/qgroundcontrol/fonts.
function(qgc_bundle_cjk_font download_dir appdir_usr_path)
    qgc_resilient_download(
        FILENAME
        "NotoSansCJKtc-Regular.otf"
        DESTINATION_DIR
        "${download_dir}"
        RESULT_VAR
        _font
        URLS
        "${_qgc_cjk_font_url}/Sans/OTF/TraditionalChinese/NotoSansCJKtc-Regular.otf"
        EXPECTED_HASH
        "SHA256=dce08bd4fd91aa8aa76ed8fea4b694c2dfb8550f67871e326843212ddbeb88b4"
        TIMEOUT
        300
        INACTIVITY_TIMEOUT
        30
        LOG_TAG
        "QGC"
    )
    qgc_resilient_download(
        FILENAME
        "NotoSansCJK-LICENSE.txt"
        DESTINATION_DIR
        "${download_dir}"
        RESULT_VAR
        _license
        URLS
        "${_qgc_cjk_font_url}/LICENSE"
        EXPECTED_HASH
        "SHA256=6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2"
        TIMEOUT
        60
        INACTIVITY_TIMEOUT
        30
        LOG_TAG
        "QGC"
    )
    file(COPY "${_font}" "${_license}" DESTINATION "${appdir_usr_path}/share/qgroundcontrol/fonts")
endfunction()
