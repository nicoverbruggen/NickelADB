include NickelHook/NickelHook.mk
override LIBRARY := libnickeladb.so
override SOURCES += plugin.cc quick-settings.cc
override MOCS += quick-settings.h
override PKGCONF += Qt5Widgets
override QRCS    += payload.qrc
include NickelHook/NickelHook.mk
