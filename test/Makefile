# Offline test of the whole chain, in a real Rack engine with a simulated
# Launch Control 3. `make check` builds and runs it, nonzero on failure.
RACK_DIR ?= /home/gg/dl/audio/Rack-SDK-2.6.6

CXXFLAGS += -g -O1 -std=c++17 -Wall -Wno-cpp -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include
LDFLAGS  += -L$(RACK_DIR) -lRack -Wl,-rpath,$(RACK_DIR)

chain: chain.cpp $(wildcard ../src/*)
	$(CXX) $(CXXFLAGS) $< -o $@ $(LDFLAGS)

check: chain
	./chain

clean:
	rm -f chain

.PHONY: check clean
