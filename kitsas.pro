# Kitsas (c) Arto Hyvättinen ja Kitsas Oy
# GPL License
#
# Tässä tiedostossa on tarvittavien kirjastojen
# määrittelyt. Muokkaa tarvittaessa tiedoston paikallista
# kopiota

# CONFIG(release, debug|release):DEFINES += QT_NO_DEBUG_OUTPUT

# Keep optimizations/NDEBUG as-is (so the hang still reproduces identically)
# but still emit a PDB, so a hang/crash can be symbolicated with real
# function names instead of raw AutoBook+0xNNNN offsets.
win32:CONFIG += force_debug_info

# MSVC on a non-UTF-8 system locale (e.g. Chinese Windows, codepage 936)
# otherwise narrows non-ASCII string literals such as tr("... ä ...") to the
# active ANSI codepage. Qt's tr() then runs QString::fromUtf8() on those
# bytes and the Scandinavian letters come out as mojibake at runtime.
# /utf-8 forces both the source and execution charset to UTF-8.
msvc:QMAKE_CXXFLAGS += /utf-8



linux {
    DEFINES += USE_ZIPLIB
    LIBS += -lzip
}

windows {
    # ---- vcpkg 位置：优先环境变量 KITSAS_VCPKG_ROOT，默认 C:/vcpkg ----
    # （不用 VCPKG_ROOT：vcvars64.bat 会把它改成 VS 自带的 vcpkg）
    VCPKG_DIR = $$(KITSAS_VCPKG_ROOT)
    isEmpty(VCPKG_DIR): VCPKG_DIR = C:/vcpkg
    VCPKG_DIR = $$clean_path($$VCPKG_DIR/installed/x64-windows)

    # ---- 头文件（含 openjpeg-2.5 子目录）----
    INCLUDEPATH += $$VCPKG_DIR/include
    INCLUDEPATH += $$VCPKG_DIR/include/openjpeg-2.5
    DEPENDPATH  += $$VCPKG_DIR/include
    DEPENDPATH  += $$VCPKG_DIR/include/openjpeg-2.5

    # ---- 链接 OpenJPEG（区分 Debug / Release）----
    debug:   LIBS += /LIBPATH:$$VCPKG_DIR/debug/lib  $$VCPKG_DIR/debug/lib/openjp2.lib
    release: LIBS += /LIBPATH:$$VCPKG_DIR/lib        $$VCPKG_DIR/lib/openjp2.lib

    # ---- 系统库 ----
    LIBS += bcrypt.lib
    LIBS += dwmapi.lib
    LIBS += dbghelp.lib
    LIBS += shlwapi.lib
    LIBS += user32.lib

    # ---- WinSparkle（自动升级）----
    INCLUDEPATH += $$PWD/3rdparty/winsparkle/include
    LIBS += -L$$PWD/3rdparty/winsparkle/x64 -lWinSparkle
    CONFIG(debug, debug|release): WINSPARKLE_DESTDIR = $$OUT_PWD/debug
    else: WINSPARKLE_DESTDIR = $$OUT_PWD/release
    QMAKE_POST_LINK += $$quote(cmd /c copy /y \"$$shell_path($$PWD/3rdparty/winsparkle/x64/WinSparkle.dll)\" \"$$shell_path($$WINSPARKLE_DESTDIR)\" >nul)$$escape_expand(\\n\\t)
}

macx {
}


# Otetaan mukaan tiedostot, joissa määritellään
# Kitsaan käyttämät Qt-määrittelyt sekä
# lähdekoodit.

include(kitsas.pri)
include(sources.pri) 
include(pdftuonti.pri)



