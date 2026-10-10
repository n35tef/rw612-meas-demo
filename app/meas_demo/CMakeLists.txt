cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(meas_demo)

target_sources(app PRIVATE
	src/main.c
	src/wifi.c
	src/stream.c
	src/sampler.c
	src/generator.c
	src/inputs.c
)

# Per-service HTTP resource list (see Zephyr's http_server sample).
zephyr_linker_sources(SECTIONS sections-rom.ld)
zephyr_linker_section(
  NAME http_resource_desc_osc_service
  KVMA RAM_REGION GROUP RODATA_REGION
)

# Embed the web page (gzipped) so the board serves it at "/".
set(gen_dir ${ZEPHYR_BINARY_DIR}/include/generated/)
generate_inc_file_for_target(app
  ${CMAKE_CURRENT_SOURCE_DIR}/../../web/index.html
  ${gen_dir}/index.html.gz.inc
  --gzip
)
