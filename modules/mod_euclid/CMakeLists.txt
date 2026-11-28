idf_component_register(
    SRCS "core/eu_model.c" "eu_mod.c"
    INCLUDE_DIRS "." "core"
    REQUIRES tulip_studio lvgl json
)
