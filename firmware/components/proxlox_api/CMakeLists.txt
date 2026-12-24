idf_component_register(
    SRCS
        "src/proxlox_api.c"
        "src/json_writer.c"
        "src/routes/chrono_pie_routes.c"
        "src/routes/device_routes.c"
        "src/routes/group_routes.c"
        "src/routes/log_routes.c"
        "src/routes/preference_routes.c"
        "src/routes/user_routes.c"
        "src/routes/web_panel_routes.c"
        "src/chrono_pies/chrono_pie_data_provider.c"
        "src/groups/group_data_provider.c"
        "src/logs/log_data_provider.c"
        "src/preferences/preference_data_provider.c"
        "src/users/user_data_provider.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "src"
    REQUIRES esp_common
    PRIV_REQUIRES esp_http_server log proxlox_permission_engine
)

idf_build_get_property(web_panel_python PYTHON)
set(web_panel_source_dir "${CMAKE_CURRENT_LIST_DIR}/../../../webpanel")
set(web_panel_generator "${CMAKE_CURRENT_LIST_DIR}/tools/prepare_web_asset.py")
set(web_panel_output_dir "${CMAKE_CURRENT_BINARY_DIR}/web_panel")

function(proxlox_embed_web_asset relative_path symbol mode)
    set(source_file "${web_panel_source_dir}/${relative_path}")
    set(gzip_file "${web_panel_output_dir}/${symbol}.gz")
    add_custom_command(
        OUTPUT "${gzip_file}"
        COMMAND "${web_panel_python}" "${web_panel_generator}"
                "${mode}" "${source_file}" "${gzip_file}"
        DEPENDS "${source_file}" "${web_panel_generator}"
        VERBATIM
    )
    target_add_binary_data("${COMPONENT_LIB}" "${gzip_file}" BINARY
                           RENAME_TO "${symbol}" DEPENDS "${gzip_file}")
endfunction()

proxlox_embed_web_asset("index.html" web_panel_index_html html)
proxlox_embed_web_asset("css/custom.css" web_panel_custom_css copy)
proxlox_embed_web_asset("js/config.js" web_panel_config_js config)
proxlox_embed_web_asset("js/api.js" web_panel_api_js copy)
proxlox_embed_web_asset("js/app.js" web_panel_app_js copy)
proxlox_embed_web_asset("vendor/tabler/tabler.min.css" web_panel_tabler_css copy)
proxlox_embed_web_asset("vendor/tabler/tabler.min.js" web_panel_tabler_js copy)
proxlox_embed_web_asset("vendor/tabler/LICENSE" web_panel_tabler_license copy)
