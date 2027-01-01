if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/ota_public.pem")
    set(ota_key ota_public.pem)
endif()
idf_component_register(
    SRCS "app_main.cpp" "diagnostics.cpp"
    INCLUDE_DIRS "."
    EMBED_TXTFILES ${ota_key}
    REQUIRES
        akp03e_usb
        companion_client
        device_config
        surface_state
        wifi_manager
        nvs_flash
        esp_http_server app_update mbedtls esp_netif
)

target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_20)
if(ota_key)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE OTA_ENABLED=1)
endif()
