CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
all: arena arena_gui
arena: src/main.cpp src/backend.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@
arena_gui: src/gui.cpp src/backend.hpp
	$(CXX) $(CXXFLAGS) src/gui.cpp -lX11 -o $@
clean:
	rm -f arena arena_gui
.PHONY: all clean
