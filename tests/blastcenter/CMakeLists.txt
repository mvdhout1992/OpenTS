# The blast position is worked out in a header, so the harness compiles nothing from code/.

opents_add_test(BlastCenterTest
    NAME blastcenter
    SOURCES blastcentertest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
