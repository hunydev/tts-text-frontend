# Only this target is needed for the static site. Use the native build's generated
# language registry and static library so the browser follows the same pack set.
add_executable(ttf_web bridge.c)
target_link_libraries(ttf_web PRIVATE tts_text_frontend_static ttf_build_flags)
set_target_properties(ttf_web PROPERTIES OUTPUT_NAME engine SUFFIX ".mjs"
                      RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/site")
set(resources "${PROJECT_SOURCE_DIR}/resources")
set(package_files manifest.ttfm common languages unicode-fallback)
foreach(item IN LISTS package_files)
  target_link_options(ttf_web PRIVATE "SHELL:--preload-file '${resources}/${item}@/resources/${item}'")
endforeach()
file(GLOB_RECURSE resource_files CONFIGURE_DEPENDS "${resources}/common/*"
     "${resources}/languages/*" "${resources}/unicode-fallback/*")
set_property(TARGET ttf_web APPEND PROPERTY LINK_DEPENDS "${resources}/manifest.ttfm" ${resource_files})
target_link_options(ttf_web PRIVATE --no-entry -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=worker
  -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=4194304 -sINITIAL_MEMORY=33554432
  "-sEXPORTED_FUNCTIONS=_malloc,_free,_web_scan,_web_open,_web_engine,_web_normalize,_web_text,_web_length,_web_release,_ttf_status_string,_ttf_engine_freeze,_ttf_engine_set_option"
  "-sEXPORTED_RUNTIME_METHODS=ccall,HEAPU8,UTF8ToString")
