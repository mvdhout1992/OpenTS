# The early explosion rule is header-only, so the harness compiles nothing from code/.

opents_add_test(AntiAirFuseTest
    NAME aafuse
    SOURCES aafusetest.cpp
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    DOCTEST
)
