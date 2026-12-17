# The Python packager owns the ARMv7le flags for both CLI and IDE builds.
find_program(QNX_QCC qcc REQUIRED)
foreach(lib AppFramework CoreFramework)
  if(NOT EXISTS "${CMAKE_SOURCE_DIR}/rhmiapp/lib/lib${lib}.A.so")
    message(FATAL_ERROR "Missing QNX library lib${lib}.A.so (see README.md)")
  endif()
endforeach()
