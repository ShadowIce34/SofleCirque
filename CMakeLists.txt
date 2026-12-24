# Codigo propio del teclado
# Recuperacion del Cirque: solo en la izquierda (central), que es donde esta
if(CONFIG_INPUT_PINNACLE AND CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
  zephyr_library()
  zephyr_library_sources(src/cirque_recovery.c)
endif()
