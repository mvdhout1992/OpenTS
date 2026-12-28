# The blast distance rules are header-only, so the harness compiles nothing from code/.

opents_add_test(BlastReachTest
    NAME blastreach
    SOURCES blastreachtest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
