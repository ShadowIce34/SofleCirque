# Codigo propio del teclado
if(CONFIG_PIM447 OR CONFIG_INPUT_PINNACLE)
  zephyr_library()
  # Mitad con la trackball
  zephyr_library_sources_ifdef(CONFIG_PIM447 src/trackball_led_off.c)
  # Mitad con el Cirque
  zephyr_library_sources_ifdef(CONFIG_INPUT_PINNACLE src/cirque_recovery.c)
endif()
