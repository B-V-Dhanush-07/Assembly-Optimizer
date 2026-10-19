# Assembly Optimizer
#
#   make            build the optimizer  ->  ./asmopt
#   make tests      build every test driver  ->  bin/test_*
#   make clean      remove build output

ifeq ($(origin CXX),default)
CXX := c++
endif
CXXFLAGS ?= -std=c++17 -O2

TARGET := asmopt

SRC := $(wildcard src/*.cpp) \
       $(wildcard src/AssemblyLines/*.cpp) \
       $(wildcard src/AssemblyLines/Instruction/*.cpp)
OBJ := $(SRC:%.cpp=build/%.o)

TEST_SRC := $(wildcard tests/test_*.cpp)
TEST_BIN := $(TEST_SRC:tests/%.cpp=bin/%)

.PHONY: all tests clean

all: $(TARGET)

$(TARGET): main.cpp $(OBJ)
	$(CXX) $(CXXFLAGS) main.cpp $(OBJ) -o $@

build/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

tests: $(TEST_BIN)

bin/%: tests/%.cpp $(OBJ)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $< $(OBJ) -o $@

clean:
	rm -rf build bin $(TARGET)

-include $(OBJ:.o=.d)