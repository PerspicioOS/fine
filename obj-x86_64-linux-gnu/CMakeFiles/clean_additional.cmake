# Additional clean files
cmake_minimum_required(VERSION 3.16)

if("${CONFIG}" STREQUAL "" OR "${CONFIG}" STREQUAL "Release")
  file(REMOVE_RECURSE
  "CMakeFiles/fine_autogen.dir/AutogenUsed.txt"
  "CMakeFiles/fine_autogen.dir/ParseCache.txt"
  "fine_autogen"
  )
endif()
