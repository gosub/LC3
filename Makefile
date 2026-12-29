RACK_DIR ?= /home/gg/dl/audio/Rack-SDK-2.6.6

SOURCES += $(wildcard src/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/plugin.mk
