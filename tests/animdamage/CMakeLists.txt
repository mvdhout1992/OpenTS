# AnimDamageTimer and AnimStageClass are header-only, so the harness compiles nothing from code/.
# It supplies the game frame counter that both timers read.

opents_add_test(AnimDamage
    NAME animdamage
    SOURCES animdamagetest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
