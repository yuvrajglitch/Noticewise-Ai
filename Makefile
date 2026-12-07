CXX ?= g++
CXXFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -O2 -Iinclude
SANFLAGS := -std=c++20 -Wall -Wextra -Wpedantic -Werror -g -O1 -fsanitize=address,undefined -Iinclude
LDFLAGS := -lssl -lcrypto -lz -lpthread

CORE_SRCS := src/config.cpp src/json.cpp src/models.cpp src/pdf_extractor.cpp src/gemini_service.cpp src/http_server.cpp
BUILD_DIR := build

.PHONY: all test test-web sanitize clean

all: $(BUILD_DIR)/noticewise-server

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/noticewise-server: $(CORE_SRCS) src/main.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) src/main.cpp -o $@ $(LDFLAGS)

test: $(BUILD_DIR)/test_noticewise test-web
	./$(BUILD_DIR)/test_noticewise

test-web:
	node --test web/test_frontend.mjs

$(BUILD_DIR)/test_noticewise: $(CORE_SRCS) tests/test_noticewise.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) $(CORE_SRCS) tests/test_noticewise.cpp -o $@ $(LDFLAGS)

sanitize: $(BUILD_DIR)
	$(CXX) $(SANFLAGS) $(CORE_SRCS) tests/test_noticewise.cpp -o $(BUILD_DIR)/test_noticewise_san $(LDFLAGS)
	./$(BUILD_DIR)/test_noticewise_san

clean:
	rm -rf $(BUILD_DIR)
