# Plain GNU make build, for anyone who does not want CMake or Visual Studio.
#
#   make              build the simulation, the cvsn scenario tool and the tests
#   make test         build and run the tests
#   make run          build and run; pass options with ARGS="--seed 1 --days 21"
#   make benchmark    time the simulation at several town sizes, and a real town of fifty thousand (needs python3)
#   make DEBUG=1      build with debug information and memory checks
#   make clean        remove everything this file built

CXX      ?= g++
CXXFLAGS ?= -Wall
CPPFLAGS += -ISource -I../Shared -MMD -MP
ALL_CXXFLAGS = -std=c++20 -pthread $(OPTIMISE) $(CXXFLAGS)

ifeq ($(DEBUG),1)
BUILD    := build/debug
OPTIMISE := -O1 -g -fsanitize=address,undefined
else
BUILD    := build/release
OPTIMISE := -O3 -DNDEBUG
endif

PROGRAM := $(BUILD)/CovidSim
TESTS   := $(BUILD)/covidsim_tests
BENCH   := $(BUILD)/covidsim_benchmark
TOOL    := $(BUILD)/cvsn
FITTER  := $(BUILD)/calibrate
RIVALS  := $(BUILD)/governments
ON_TIME := $(BUILD)/punctuality
SAME    := $(BUILD)/fingerprint
RATES   := $(BUILD)/crime_rates

# Two source folders have spaces in their names, which make splits into separate words.
# Keeping only the words that end in .cpp, without their folders, puts the names back together.
names = $(patsubst %.cpp,%,$(notdir $(filter %.cpp,$(1))))

MAIN_OBJ  := $(BUILD)/source/CovidSim.o
CORE_OBJS := $(addprefix $(BUILD)/source/,$(addsuffix .o,$(filter-out CovidSim,$(call names,$(wildcard Source/*.cpp))))) \
             $(addprefix $(BUILD)/buildings/,$(addsuffix .o,$(call names,$(wildcard Source/Building\ types/*.cpp)))) \
             $(addprefix $(BUILD)/transport/,$(addsuffix .o,$(call names,$(wildcard Source/Public\ transport\ buildings/*.cpp)))) \
             $(patsubst ../Shared/%.cpp,$(BUILD)/shared/%.o,$(wildcard ../Shared/*.cpp))
TEST_OBJS := $(BUILD)/tests/tests.o $(BUILD)/tests/editor_tests.o $(BUILD)/tests/population_tests.o $(BUILD)/tests/world_tests.o $(BUILD)/tests/behaviour_tests.o $(BUILD)/tests/transport_tests.o $(BUILD)/tests/health_tests.o $(BUILD)/tests/recreation_tests.o $(BUILD)/tests/mixing_tests.o $(BUILD)/tests/cars_tests.o $(BUILD)/tests/meetup_tests.o $(BUILD)/tests/governance_tests.o $(BUILD)/tests/together_tests.o $(BUILD)/tests/travel_tests.o $(BUILD)/tests/routes_tests.o $(BUILD)/tests/roads_tests.o $(BUILD)/tests/closures_tests.o $(BUILD)/tests/parking_tests.o $(BUILD)/tests/slowdowns_tests.o $(BUILD)/tests/fingerprint_tests.o $(BUILD)/tests/beds_tests.o $(BUILD)/tests/money_tests.o $(BUILD)/tests/approval_tests.o $(BUILD)/tests/crime_tests.o $(BUILD)/tests/police_tests.o $(BUILD)/tests/prison_tests.o $(BUILD)/tests/base_town_tests.o $(BUILD)/tests/benefits_tests.o $(BUILD)/tests/records_tests.o
BENCH_OBJ := $(BUILD)/tests/benchmark.o
TOOL_OBJ  := $(BUILD)/tools/cvsn.o
FIT_OBJ   := $(BUILD)/tools/calibrate.o
RIVAL_OBJ := $(BUILD)/tools/governments.o
TIME_OBJ  := $(BUILD)/tools/punctuality.o
SAME_OBJ  := $(BUILD)/tools/fingerprint.o
RATE_OBJ  := $(BUILD)/tools/crime_rates.o

.PHONY: all test run benchmark clean

all: $(PROGRAM) $(TOOL) $(TESTS) $(FITTER) $(RIVALS) $(ON_TIME) $(SAME) $(RATES)

test: all
	./$(TESTS)

run: $(PROGRAM)
	./$(PROGRAM) $(ARGS)

# The second is a real town, made on the spot by the generator. Neither passes or fails.
SPEED_TOWN = $(BUILD)/speed-town
benchmark: $(BENCH) $(TOOL)
	./$(BENCH) $(ARGS)
	python3 ../Scenarios/make_town.py --people 50000 > $(SPEED_TOWN).txt
	rm -f $(SPEED_TOWN).cvsn
	./$(TOOL) edit $(SPEED_TOWN).cvsn < $(SPEED_TOWN).txt > /dev/null
	./$(BENCH) --town $(SPEED_TOWN).cvsn

clean:
	rm -rf build/debug build/release

$(PROGRAM): $(MAIN_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(TESTS): $(TEST_OBJS) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(FITTER): $(FIT_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(TOOL): $(TOOL_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(RIVALS): $(RIVAL_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(ON_TIME): $(TIME_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(SAME): $(SAME_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(RATES): $(RATE_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(RATE_OBJ): Tools/crime_rates.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(SAME_OBJ): Tools/fingerprint.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(TIME_OBJ): Tools/punctuality.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(RIVAL_OBJ): Tools/governments.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(FIT_OBJ): Tools/calibrate.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(TOOL_OBJ): Tools/cvsn.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(BENCH): $(BENCH_OBJ) $(CORE_OBJS)
	$(CXX) $(ALL_CXXFLAGS) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BENCH_OBJ): Tests/benchmark.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(BUILD)/source/%.o: Source/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(BUILD)/buildings/%.o: Source/Building\ types/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(BUILD)/transport/%.o: Source/Public\ transport\ buildings/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

$(BUILD)/shared/%.o: ../Shared/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(ALL_CXXFLAGS) -c "$<" -o $@

# The tests run the real program, so they need to know where it is, and ask make what it would build.
$(TEST_OBJS): $(BUILD)/tests/%.o: Tests/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) -DCOVIDSIM_EXE='"$(abspath $(PROGRAM))"' -DCVSN_EXE='"$(abspath $(TOOL))"' -DCOVIDSIM_MAKE_FOLDER='"$(CURDIR)"' -DCOVIDSIM_BUILD='"$(BUILD)"' -DCOVIDSIM_SCENARIOS='"$(abspath ../Scenarios)"' $(ALL_CXXFLAGS) -c "$<" -o $@

-include $(MAIN_OBJ:.o=.d) $(CORE_OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(BENCH_OBJ:.o=.d) $(TOOL_OBJ:.o=.d) $(FIT_OBJ:.o=.d) $(RIVAL_OBJ:.o=.d) $(TIME_OBJ:.o=.d) $(SAME_OBJ:.o=.d) $(RATE_OBJ:.o=.d)
