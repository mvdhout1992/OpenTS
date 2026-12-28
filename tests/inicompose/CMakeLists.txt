# The INI reader and everything that brings other files into it are compiled straight into the
# harness, along with the mixfile search and file classes the game finds those files through.
# It lives outside code/ so that the recursive glob building OpenTS cannot pick this target's
# entry point up.

opents_add_test(IniCompose
    NAME inicompose
    SOURCES
        inicomposecontract.cpp
        inifilescontract.cpp
        inihostcontract.cpp
        hotkeyinicontract.cpp
    ENGINE
        ini.cpp
        inicompose.cpp
        ccinicomp.cpp
        inihost.cpp
        hotkeyini.cpp
        mixfile.cpp
        ccfile.cpp
        cdfile.cpp
        bfiofile.cpp
        ramfile.cpp
        rawfile.cpp
        file.cpp
        file_posix.cpp
        file_win.cpp
        dbgprint.cpp
        utf8.cpp
        b64pipe.cpp
        b64straw.cpp
        base64.cpp
        buff.cpp
        crc.cpp
        cstraw.cpp
        int.cpp
        mpmath.cpp
        pipe.cpp
        pk.cpp
        pkstraw.cpp
        blwstraw.cpp
        blowfish.cpp
        rndstraw.cpp
        shastraw.cpp
        sha.cpp
        straw.cpp
        trim.cpp
        xpipe.cpp
        xstraw.cpp
    INCLUDES ${OPENTS_GENERATED_DIR}
    DEFINITIONS WIN32 _WINDOWS _MBCS NOMINMAX
    FLOAT
    UTF8
    STAMP
    DOCTEST
)
