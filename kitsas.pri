
QT += gui
QT += widgets
QT += sql
QT += printsupport
QT += network
QT += svg
QT += xml
QT += pdf
QT += pdfwidgets
QT += webenginewidgets quickwidgets
QT += webchannel

equals(QT_MAJOR_VERSION,6) {
    QT += core5compat
    QT += svgwidgets
}

CONFIG += c++14

TARGET = AutoBook
VERSION = 1.0.1

TEMPLATE = app

SOURCES += main.cpp

DISTFILES += \
    uusikp/luo.sql \
    aloitussivu/qrc/avaanappi.png \
    aloitussivu/qrc/aloitus.css \
    uusikp/update3.sql

TRANSLATIONS = tr/kitsas_en.ts \
               tr/kitsas_fi.ts \
               tr/kitsas_zh_CN.ts \
               tr/kitsas_sv.ts \
               tr/kitsas_ru.ts \
               tr/kitsas_et.ts \
               tr/kitsas_tr.ts \
               tr/kitsas_fa.ts \
               tr/kitsas_th.ts \
               tr/kitsas_es.ts \
               tr/kitsas_vi.ts \
               tr/kitsas_uk.ts

RC_ICONS = autobook-dark.ico
