idf_component_register(
	SRCS "main.cpp" "ams_client.c" "ble_ams.c" "ams_bridge.cpp"
	INCLUDE_DIRS "."
	REQUIRES bt nvs_flash arduino-esp32 TFT_eSPI
)