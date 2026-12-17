# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "Debug")
  file(REMOVE_RECURSE
  "CMakeFiles\\RideCARE_autogen.dir\\AutogenUsed.txt"
  "CMakeFiles\\RideCARE_autogen.dir\\ParseCache.txt"
  "RideCARE_autogen"
  )
endif()
