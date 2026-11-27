include NickelHook/NickelHook.mk
override LIBRARY := libnickeladb.so
override SOURCES += plugin.cc
override QRCS    += payload.qrc
include NickelHook/NickelHook.mk
