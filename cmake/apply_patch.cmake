# Idempotentne nakładanie łatki na źródła zależności (PATCH_COMMAND w FetchContent).
# Uruchamiane w katalogu źródeł: cmake -DPATCH=<plik> -P apply_patch.cmake
execute_process(COMMAND git apply --reverse --check --ignore-whitespace ${PATCH}
  RESULT_VARIABLE already OUTPUT_QUIET ERROR_QUIET)
if(already EQUAL 0)
  message(STATUS "Łatka już nałożona: ${PATCH}")
  return()
endif()
execute_process(COMMAND git apply --ignore-whitespace ${PATCH} RESULT_VARIABLE code)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "Nie udało się nałożyć łatki: ${PATCH}")
endif()
