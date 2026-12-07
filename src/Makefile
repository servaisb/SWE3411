
# QuickNotes SLICE-3 Makefile
# Source files are kept in the project root.

CXX ?= g++
TARGET := quicknotes
BUILD_DIR := build

CXXFLAGS ?= -std=c++17 -Wall -Wextra -Wpedantic -O2
CPPFLAGS += -I.

SOURCES := \
	main.cpp \
	NoteChange.cpp \
	OfflineNoteStore.cpp \
	ConnectivityMonitor.cpp \
	SyncClient.cpp \
	SyncMetrics.cpp
OBJECTS := $(SOURCES:%.cpp=$(BUILD_DIR)/%.o)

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

$(BUILD_DIR)/%.o: %.cpp | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

# Unit tests cover offline store + SLICE-3 latency helpers.
# Live HTTP reconnect flush requires the Slice-1 host and is exercised manually.
test: | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) test_main.cpp \
		NoteChange.cpp OfflineNoteStore.cpp SyncMetrics.cpp \
		-o $(BUILD_DIR)/quicknotes_tests -lsqlite3
	./$(BUILD_DIR)/quicknotes_tests

clean:
	rm -rf $(BUILD_DIR) $(TARGET) $(TARGET).exe quicknotes-test.db \
		quicknotes-test.db-wal quicknotes-test.db-shm

help:
	@echo "make        Build the QuickNotes executable"
	@echo "make test   Build and run the QuickNotes tests"
	@echo "make clean  Remove generated files"
