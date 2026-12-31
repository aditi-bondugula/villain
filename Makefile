CXXFLAGS = -std=c++17 -O3 -Wall -Wextra
SOLVER = src/solver.cpp src/range.cpp
HEADERS = src/cards.hpp src/range.hpp src/solver.hpp

villain: src/main.cpp $(SOLVER) $(HEADERS)
	$(CXX) $(CXXFLAGS) src/main.cpp $(SOLVER) -o villain

run_tests: tests/test.cpp $(SOLVER) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc tests/test.cpp $(SOLVER) -o run_tests

test: run_tests
	./run_tests

clean:
	rm -f villain run_tests

.PHONY: test clean
