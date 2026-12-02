CXXFLAGS := -std=c++17 -O1 -g -Wall -Wextra -I../../src

scene_test: test_main.cpp ../../src/player.cpp ../../src/*.h expected.h
	$(CXX) $(CXXFLAGS) test_main.cpp ../../src/player.cpp -o $@
	./scene_test

clean:
	rm -f scene_test
