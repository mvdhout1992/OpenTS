# AnimSpawnList and AnimStageClass do their work in headers, so the harness compiles nothing from
# code/. It supplies the game frame counter that the stage timer reads.

opents_add_test(AnimSpawn
    NAME animspawn
    SOURCES animspawntest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
