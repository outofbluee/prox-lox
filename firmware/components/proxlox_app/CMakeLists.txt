idf_component_register(
    SRCS "src/proxlox_app.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES proxlox_api proxlox_permission_engine log
)
