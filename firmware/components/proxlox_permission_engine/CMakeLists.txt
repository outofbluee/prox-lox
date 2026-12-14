set(PERMISSION_ENGINE_SOURCE_DIR
    "${CMAKE_CURRENT_LIST_DIR}/../../../permission_engine/src")

idf_component_register(
    SRCS
        "src/permission_engine_adapter.cpp"
        "${PERMISSION_ENGINE_SOURCE_DIR}/permission_engine/PermissionEngine.cpp"
        "${PERMISSION_ENGINE_SOURCE_DIR}/permission_engine/ChronoPie.cpp"
        "${PERMISSION_ENGINE_SOURCE_DIR}/storage/StorageManager.cpp"
        "${PERMISSION_ENGINE_SOURCE_DIR}/storage/JsonCodec.cpp"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "${PERMISSION_ENGINE_SOURCE_DIR}"
    PRIV_REQUIRES arduino-esp32 arduinojson freertos
)

target_compile_features(${COMPONENT_LIB} PRIVATE cxx_std_17)
