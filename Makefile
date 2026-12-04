CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
all: arena arena_gui arena_server
arena_server: src/server.cpp src/reversi.hpp src/backend.hpp
	$(CXX) $(CXXFLAGS) -Ivendor/root/usr/include src/server.cpp -Lvendor/root/usr/lib/x86_64-linux-gnu -Wl,-rpath,'$$ORIGIN/vendor/root/usr/lib/x86_64-linux-gnu' -lcpp-httplib -lcrypto -pthread -o $@
arena: src/main.cpp src/backend.hpp
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@
arena_gui: src/gui.cpp src/backend.hpp
	$(CXX) $(CXXFLAGS) -Ivendor/root/usr/include -Ivendor/root/usr/include/freetype2 src/gui.cpp -lX11 -l:libXft.so.2 -l:libfontconfig.so.1 -o $@
clean:
	rm -f arena arena_gui arena_server
.PHONY: all clean
