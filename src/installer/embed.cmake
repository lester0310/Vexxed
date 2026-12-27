# Keep setup self-contained even when the executable is launched from a
# different working directory. Only original, pre-disc artwork is embedded.
file(WRITE "${output}" "#include <span>\nnamespace vexxed::installer {\n")
set(gate "${CMAKE_CURRENT_LIST_DIR}/gate.png")
set(controls "${CMAKE_CURRENT_LIST_DIR}/controls.png")
foreach(name gate controls icon)
  file(READ "${${name}}" hex HEX)
  string(REGEX REPLACE "(..)" "0x\\1," bytes "${hex}")
  string(REPEAT "....." 16 row)
  string(REGEX REPLACE "(${row})" "\\1\n" bytes "${bytes}")
  file(APPEND "${output}" "std::span<const unsigned char> ${name}() {\nstatic constexpr unsigned char data[] = {\n${bytes}};\nreturn data;\n}\n")
endforeach()
file(APPEND "${output}" "}\n")
