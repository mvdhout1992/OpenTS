# The Middle event schedule is header-only. The harness compiles the save stream and the checksum
# engine from code/ to check what a save and a sync check carry, and supplies the game frame
# counter that the stage timer reads.

opents_add_test(AnimMiddleTest
    NAME animmiddle
    SOURCES animmiddletest.cpp
    ENGINE
        crc.cpp
        dbgprint.cpp
        savestream.cpp
        swizzle.cpp
    INCLUDES ${OPENTS_GENERATED_DIR}
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
