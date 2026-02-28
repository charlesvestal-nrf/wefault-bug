idf_component_register(
  SRCS "main.c" "cmd_app.c"
  INCLUDE_DIRS "."
  REQUIRES
    esp_wifi
    nvs_flash
    console
    esp_http_client
)
