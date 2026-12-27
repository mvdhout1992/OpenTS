# The script runtime reaches the game only through HostClass, so the harness replaces the game
# with a small stand-in and needs no game data.

opents_add_test(ScriptTest
    NAME script
    SOURCES scripttest.cpp
    ENGINE
        script/scriptapi.cpp
        script/scriptlib.cpp
        script/scriptmap.cpp
        script/scriptprompt.cpp
        script/scriptruntime.cpp
        script/scriptvalue.cpp
        script/scriptwatch.cpp
        sha256.cpp
    LIBRARIES opentslua
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    FLOAT
    DOCTEST
)
