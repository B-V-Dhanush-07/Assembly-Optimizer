# RISC-V Assembly Optimizer
#
#   make            builds cli                               ->  dist/asmopt-cli
#	make all        builds cli,gui,linux appimage
#   make cli        builds cli                               ->  dist/asmopt-cli
#   make gui        build the Qt GUI                         ->  dist/asmopt-gui
#   make appimage   build the GUI as a Linux AppImage        ->  dist/*.AppImage  (needs podman)
#   make tests      build every test driver                  ->  build/tests/
#   make sched-test build and run the scheduling test (both pipeline models)
#   make cpus       list the processors (CPU=fwd or CPU=nofwd, and the Kites VMs)
#   make run IN=prog.s [OUT=out.s] [PASSES=all] [CPU=fwd] [VERIFY=1] [CYCLES=1]
#                   optimize one file for one processor (VERIFY=1: also check it on Kites,
#                   CYCLES=1: print the cycle / time estimate before and after)
#   make clean      delete build/

ifeq ($(origin CXX),default)
CXX := c++
endif
CXXFLAGS ?= -std=c++20 -O2

TARGET := dist/asmopt-cli

SRC := $(wildcard src/*.cpp) \
       $(wildcard src/AssemblyLines/*.cpp) \
       $(wildcard src/AssemblyLines/Instruction/*.cpp)
OBJ := $(SRC:%.cpp=build/cli/%.o)

TEST_SRC := $(wildcard tests/test_*.cpp)
TEST_BIN := $(TEST_SRC:tests/%.cpp=build/tests/%)

# make run: what to optimize and for which processor (see "make cpus")
IN     ?=
OUT    ?= $(basename $(IN))_opt.s
PASSES ?= all
CPU    ?= fwd

.PHONY: all cli gui appimage tests sched-test cpus run clean

all: cli gui appimage

cli: main.cpp $(OBJ)
	@mkdir -p dist
	$(CXX) $(CXXFLAGS) main.cpp $(OBJ) -o $(TARGET)
	@echo "Built dist/asmopt-cli"

build/cli/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

tests: $(TEST_BIN) build/tests/test_SCHED

# the scheduling test lives in its own folder; it checks both latency models
build/tests/test_SCHED: tests/test_SCHED/test_SCHED.cpp $(OBJ)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $< $(OBJ) -o $@

sched-test: build/tests/test_SCHED
	./build/tests/test_SCHED

cpus: cli
	@./dist/asmopt-cli --cpu list

run: cli
	@test -n "$(IN)" || { echo "usage: make run IN=prog.s [OUT=out.s] [PASSES=all] [CPU=name] [VERIFY=1] [CYCLES=1]  (make cpus lists CPU names)"; exit 2; }
	./dist/asmopt-cli $(IN) $(OUT) $(PASSES) --cpu $(CPU) $(if $(VERIFY),--verify) $(if $(CYCLES),--cycles)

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