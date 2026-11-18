# RISC-V Assembly Optimizer
#
#   make            builds cli                               ->  dist/asmopt-cli
#	make cli        builds cli                               ->  dist/asmopt-cli
#   make gui        build the Qt GUI                         ->  dist/asmopt-gui
#   make appimage   build the GUI as a Linux AppImage        ->  dist/*.AppImage  (needs podman)
#   make tests      build every test driver                  ->  build/tests/
#   make clean      delete build/ and the two programs in dist/ 

ifeq ($(origin CXX),default)
CXX := c++
endif
CXXFLAGS ?= -std=c++17 -O2

TARGET := dist/asmopt-cli

SRC := $(wildcard src/*.cpp) \
       $(wildcard src/AssemblyLines/*.cpp) \
       $(wildcard src/AssemblyLines/Instruction/*.cpp)
OBJ := $(SRC:%.cpp=build/cli/%.o)

TEST_SRC := $(wildcard tests/test_*.cpp)
TEST_BIN := $(TEST_SRC:tests/%.cpp=build/tests/%)

.PHONY: all cli gui appimage tests clean

all: cli gui appimage

cli: main.cpp $(OBJ)
	@mkdir -p dist
	$(CXX) $(CXXFLAGS) main.cpp $(OBJ) -o $(TARGET)
	@echo "Built dist/asmopt-cli"

build/cli/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

tests: $(TEST_BIN)

build/tests/%: tests/%.cpp $(OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $< $(OBJ) -o $@

gui:
	cmake -S . -B build/gui -DCMAKE_BUILD_TYPE=Release
	cmake --build build/gui -j
	@echo "Built dist/asmopt-gui"

appimage :
	./packaging/build-appimage.sh

clean:
	rm -rf build

-include $(OBJ:.o=.d)