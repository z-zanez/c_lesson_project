CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
all: arena
arena: src/main.cpp
	$(CXX) $(CXXFLAGS) $< -o $@
clean:
	rm -f arena
.PHONY: all clean
