CXXFLAGS = -std=c++17 -O3 -Wall -Wextra
SOLVER = src/solver.cpp src/range.cpp
PROFILER = src/profiler.cpp $(SOLVER)
EXPLOIT = src/exploit.cpp $(PROFILER)
HEADERS = $(wildcard src/*.hpp experiments/*.hpp)

villain: src/main.cpp $(SOLVER) $(HEADERS)
	$(CXX) $(CXXFLAGS) src/main.cpp $(SOLVER) -o villain

profile: experiments/profile.cpp $(PROFILER) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc experiments/profile.cpp $(PROFILER) -o profile

exploit: experiments/exploit.cpp $(EXPLOIT) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc experiments/exploit.cpp $(EXPLOIT) -o exploit

run_tests: tests/test.cpp $(SOLVER) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc tests/test.cpp $(SOLVER) -o run_tests

run_profiler_tests: tests/profiler_test.cpp $(PROFILER) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc tests/profiler_test.cpp $(PROFILER) -o run_profiler_tests

run_exploit_tests: tests/exploit_test.cpp $(EXPLOIT) $(HEADERS)
	$(CXX) $(CXXFLAGS) -Isrc tests/exploit_test.cpp $(EXPLOIT) -o run_exploit_tests

test: run_tests run_profiler_tests run_exploit_tests
	./run_tests
	./run_profiler_tests
	./run_exploit_tests

clean:
	rm -f villain profile exploit run_tests run_profiler_tests run_exploit_tests

.PHONY: test clean
