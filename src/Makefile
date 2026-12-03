
# QuickNotes SLICE-2 Makefile

CXX := g++
TARGET := quicknotes
BUILD_DIR := build

CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -I.

SOURCES := \
    main.cpp \
    NoteChange.cpp \
    OfflineNoteStore.cpp \
    ConnectivityMonitor.cpp

OBJECTS := $(SOURCES:%.cpp=$(BUILD_DIR)/%.o)

CURL_CFLAGS := $(shell pkg-config --cflags libcurl 2>/dev/null)
CURL_LIBS := $(shell pkg-config --libs libcurl 2>/dev/null)

ifeq ($(strip $(CURL_LIBS)),)
    CURL_LIBS := -lcurl
endif

CPPFLAGS += $(CURL_CFLAGS)
LDLIBS += -lsqlite3 $(CURL_LIBS)

.PHONY: all clean help

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(TARGET).exe

help:
	@echo "make        Build QuickNotes"
	@echo "make clean  Remove generated files"
