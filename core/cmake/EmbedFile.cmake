# Writes OUT as a C++ source defining `const char* const VAR` with the
# contents of IN, split into raw-string chunks (MSVC caps one literal at 16 KB).
file(READ "${IN}" content)
string(LENGTH "${content}" len)
set(body "")
set(pos 0)
while(pos LESS len)
  string(SUBSTRING "${content}" ${pos} 4000 chunk)
  string(APPEND body "R\"srlib(${chunk})srlib\"\n")
  math(EXPR pos "${pos} + 4000")
endwhile()
file(WRITE "${OUT}.tmp" "// Generated from ${IN}. Do not edit.\nnamespace sr {\nextern const char* const ${VAR};\nconst char* const ${VAR} =\n${body};\n}\n")
file(COPY_FILE "${OUT}.tmp" "${OUT}" ONLY_IF_DIFFERENT)
