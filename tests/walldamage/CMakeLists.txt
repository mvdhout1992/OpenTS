# The rule for what an explosion does to a wall is header-only, so the harness compiles nothing from
# code/.

opents_add_test(WallDamageTest
    NAME walldamage
    SOURCES walldamagetest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
