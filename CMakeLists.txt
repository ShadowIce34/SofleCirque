# Codigo propio del teclado
if(CONFIG_PIM447 OR CONFIG_INPUT_PINNACLE)
  zephyr_library()
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)
  # Mitad con la trackball
  zephyr_library_sources_ifdef(CONFIG_PIM447 src/trackball_led_off.c)
  # Mitad con el Cirque (izquierda, central)
  if(CONFIG_INPUT_PINNACLE)
    zephyr_library_include_directories(${ZEPHYR_CIRQUE_INPUT_MODULE_MODULE_DIR}/drivers/input)
  endif()
  zephyr_library_sources_ifdef(CONFIG_INPUT_PINNACLE
    src/cirque_recovery.c
    src/input_processor_swipe.c
  )
endif()
