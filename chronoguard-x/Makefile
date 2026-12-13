QNX_CXX ?= q++
QNX_VARIANT ?= gcc_ntox86_64
CPPFLAGS += -Iinclude -D_QNX_SOURCE
CXXFLAGS += -std=c++17 -O2 -Wall -Wextra -Wpedantic
LDLIBS += -lcrypto

sources := $(wildcard src/*.cpp)
headers := $(wildcard include/*.hpp)

chronoguard-x: $(sources) $(headers)
	$(QNX_CXX) -V$(QNX_VARIANT) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $(sources) -o $@ $(LDLIBS)
