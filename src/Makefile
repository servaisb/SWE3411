# QuickNotes SLICE-2 Makefile
# Builds one application executable: ./quicknotes (quicknotes.exe on Windows)

CXX ?= g++
TARGET := quicknotes
BUILD_DIR := build

CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -Isrc

SOURCES := \
	src/main.cpp \
	src/NoteChange.cpp \
	src/OfflineNoteStore.cpp \
	src/ConnectivityMonitor.cpp
OBJECTS := $(SOURCES:src/%.cpp=$(BUILD_DIR)/%.o)

# Prefer pkg-config so libcurl's transitive dependencies are included.
CURL_CFLAGS := $(shell pkg-config --cflags libcurl 2>/dev/null)
CURL_LIBS := $(shell pkg-config --libs libcurl 2>/dev/null)
ifeq ($(strip $(CURL_LIBS)),)
  CURL_LIBS := -lcurl
endif

CPPFLAGS += $(CURL_CFLAGS)
LDLIBS += -lsqlite3 $(CURL_LIBS)

.PHONY: all clean test help

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

# Optional test executable; the default 'make' target still creates only quicknotes.
test: | $(BUILD_DIR)
	$(CXX) -std=c++17 -Wall -Wextra -Wpedantic -O2 -Isrc \
		tests/test_main.cpp src/NoteChange.cpp src/OfflineNoteStore.cpp \
		-o $(BUILD_DIR)/quicknotes_tests -lsqlite3
	./$(BUILD_DIR)/quicknotes_tests

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(TARGET).exe

help:
	@echo "make        Build the QuickNotes executable"
	@echo "make test   Build and run the tests"
	@echo "make clean Remove generated files"
