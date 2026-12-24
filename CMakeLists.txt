# Codigo propio del teclado. Solo se compila en la mitad que lleva la trackball.
if(CONFIG_PIM447)
  zephyr_library()
  zephyr_library_sources(src/trackball_led_off.c)
endif()
