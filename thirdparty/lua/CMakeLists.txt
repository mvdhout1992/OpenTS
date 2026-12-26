# A vendored copy of Lua 5.5.1 for mod scripts; README.md lists the changes.
#
# Lua is compiled as C++, so that a script error unwinds through engine code as an exception
# and runs its destructors. opentslua.h replaces the parts of Lua that can differ between
# machines, and every file that includes lua.h must see the same replacements.
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
set_source_files_properties(${LUA_SOURCES} PROPERTIES LANGUAGE CXX)

add_library(opentslua STATIC ${LUA_SOURCES})
target_compile_features(opentslua PRIVATE cxx_std_20)
target_include_directories(opentslua PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(opentslua PUBLIC "LUA_USER_H=\"opentslua.h\"")
target_link_libraries(opentslua PUBLIC muslmath)

# Fusing a multiply and an add changes the rounding of a script's arithmetic.
target_compile_options(opentslua PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/EHsc /fp:precise /W0>
    $<$<AND:$<CXX_COMPILER_ID:Clang>,$<STREQUAL:${CMAKE_CXX_COMPILER_FRONTEND_VARIANT},MSVC>>:/EHsc /clang:-ffp-contract=off -w>
    $<$<AND:$<CXX_COMPILER_ID:GNU,Clang>,$<NOT:$<STREQUAL:${CMAKE_CXX_COMPILER_FRONTEND_VARIANT},MSVC>>>:-ffp-contract=off -w>
)
if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
    target_compile_options(opentslua PRIVATE /arch:SSE2)
endif()
