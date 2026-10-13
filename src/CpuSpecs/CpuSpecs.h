#ifndef CPU_SPECS_H
#define CPU_SPECS_H

#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using namespace std;

// Information about one cache level (as seen by CPU 0)
struct CacheInfo {
    int level = 0;
    string type;   
    long size_kb = 0;
    int line_size = 0;    // bytes
    int ways = 0;
    int sets = 0;
    string shared_with;   // CPUs that share this cache
};

class CpuSpecs {
protected:
    // identity
    string vendor;
    string model_name;
    string architecture;
    string microcode;
    int family;
    int model;
    int stepping;

    // topology
    int sockets;
    int physical_cores;
    int logical_cores;
    int online_cores;
    int threads_per_core;
    int numa_nodes;

    // frequency
    double current_mhz;
    double min_mhz;
    double max_mhz;
    double bogomips;
    string governor;

    // caches and features
    vector<CacheInfo> caches;
    vector<string> flags;

    // system
    bool virtualized;
    int word_bits;
    long page_size;
    int cache_line_bytes;
    uint64_t total_ram_bytes;
    string byte_order;

    // anything else the kernel reports (address sizes, ARM part numbers, RISC-V isa, ...)
    vector<pair<string, string>> extra;

    // detection steps used by detect()
    void reset();
    void readSystemInfo();
    void readProcCpuinfo();
    void readFrequency();
    void readCaches();
    void readCpuid();

public:
    CpuSpecs();
    virtual ~CpuSpecs();

    // (Re)read all specifications from the machine. Called by the constructor.
    void detect();

    // identity
    const string& getVendor() const;
    const string& getModelName() const;
    const string& getArchitecture() const;
    const string& getMicrocode() const;
    int getFamily() const;
    int getModel() const;
    int getStepping() const;
    bool isVirtualized() const;

    // topology
    int getSockets() const;
    int getPhysicalCores() const;
    int getLogicalCores() const;
    int getOnlineCores() const;
    int getThreadsPerCore() const;
    int getNumaNodes() const;

    // frequency
    double getCurrentMHz() const;
    double getMinMHz() const;
    double getMaxMHz() const;
    double getBogomips() const;
    const string& getGovernor() const;

    // caches and features
    const vector<CacheInfo>& getCaches() const;
    const vector<string>& getFlags() const;
    bool hasFlag(const string& flag) const;

    // system
    int getWordBits() const;
    long getPageSize() const;
    int getCacheLineBytes() const;
    uint64_t getTotalRamBytes() const;
    const string& getByteOrder() const;
    const vector<pair<string, string>>& getExtra() const;

    // output
    virtual void printSpecs(ostream& os = cout, bool all_flags = false) const;
    string toJson() const;
};

#endif