#include "CpuSpecs.h"

#include <dirent.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

#if defined(__x86_64__) || defined(__i386__)
#include <cpuid.h>
#define CPUSPECS_X86 1
#endif

// ---------------------------------------------------------------------------
// Helper functions (private to this file)
// ---------------------------------------------------------------------------
namespace {

string trim(const string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    if (b == string::npos) return "";
    size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

bool readFile(const string& path, string& out) {
    ifstream f(path);
    if (!f) return false;
    stringstream ss;
    ss << f.rdbuf();
    out = trim(ss.str());
    return true;
}

bool readLong(const string& path, long& v) {
    string s;
    if (!readFile(path, s) || s.empty()) return false;
    char* end = nullptr;
    v = strtol(s.c_str(), &end, 10);
    return end != s.c_str();
}

bool dirExists(const string& path) {
    DIR* d = opendir(path.c_str());
    if (!d) return false;
    closedir(d);
    return true;
}

// "32K" -> 32, "1M" -> 1024, "2G" -> 2097152
long parseSizeKB(const string& s) {
    if (s.empty()) return 0;
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    if (end == s.c_str()) return 0;
    char u = *end;
    if (u == 'M' || u == 'm') v *= 1024;
    else if (u == 'G' || u == 'g') v *= 1024 * 1024;
    return (long)v;
}

int toInt(const string& s, int def = -1) {
    if (s.empty()) return def;
    char* end = nullptr;
    long v = strtol(s.c_str(), &end, 0);
    return end == s.c_str() ? def : (int)v;
}

vector<string> splitWords(const string& s) {
    vector<string> out;
    istringstream is(s);
    string w;
    while (is >> w) out.push_back(w);
    return out;
}

string formatKB(long kb) {
    ostringstream o;
    if (kb >= 1024 * 1024 && kb % (1024 * 1024) == 0) o << kb / (1024 * 1024) << " GiB";
    else if (kb >= 1024 && kb % 1024 == 0)            o << kb / 1024 << " MiB";
    else                                              o << kb << " KiB";
    return o.str();
}

string formatBytes(uint64_t b) {
    ostringstream o;
    o << fixed << setprecision(2);
    if (b >= (1ULL << 30)) o << (double)b / (1ULL << 30) << " GiB";
    else if (b >= (1ULL << 20)) o << (double)b / (1ULL << 20) << " MiB";
    else o << b << " B";
    return o.str();
}

string jsonEscape(const string& s) {
    string o;
    for (unsigned char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
                else o += (char)c;
        }
    }
    return o;
}

}  // namespace

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------
CpuSpecs::CpuSpecs() {
    detect();
}

CpuSpecs::~CpuSpecs() {}

void CpuSpecs::reset() {
    vendor.clear(); model_name.clear(); architecture.clear(); microcode.clear();
    family = model = stepping = -1;
    sockets = physical_cores = logical_cores = online_cores = threads_per_core = numa_nodes = 0;
    current_mhz = min_mhz = max_mhz = bogomips = 0;
    governor.clear();
    caches.clear();
    flags.clear();
    virtualized = false;
    word_bits = 0;
    page_size = 0;
    cache_line_bytes = 0;
    total_ram_bytes = 0;
    byte_order.clear();
    extra.clear();
}

void CpuSpecs::detect() {
    reset();
    readSystemInfo();
    readProcCpuinfo();
    readFrequency();
    readCaches();
    readCpuid();
    virtualized = hasFlag("hypervisor");
}


// Detection steps
void CpuSpecs::readSystemInfo() {
    struct utsname un;
    if (uname(&un) == 0) architecture = un.machine;

    word_bits = (int)(sizeof(void*) * 8);
    page_size = sysconf(_SC_PAGESIZE);
    long pages = sysconf(_SC_PHYS_PAGES);
    if (pages > 0 && page_size > 0) total_ram_bytes = (uint64_t)pages * (uint64_t)page_size;

    long online = sysconf(_SC_NPROCESSORS_ONLN);
    online_cores = online > 0 ? (int)online : 0;

    const uint16_t probe = 1;
    byte_order = (*(const uint8_t*)&probe == 1) ? "Little Endian" : "Big Endian";

#ifdef _SC_LEVEL1_DCACHE_LINESIZE
    long cl = sysconf(_SC_LEVEL1_DCACHE_LINESIZE);
    if (cl > 0) cache_line_bytes = (int)cl;
#endif
}

void CpuSpecs::readProcCpuinfo() {
    map<string, string> first;                       // first value seen for each key
    set<pair<string, string>> core_ids;
    set<string> socket_ids;
    int processor_blocks = 0, cpu_cores_field = 0;
    double mhz_sum = 0;
    int mhz_count = 0;

    ifstream f("/proc/cpuinfo");
    string line;
    map<string, string> block;
    auto flush = [&]() {
        if (block.empty()) return;
        if (block.count("processor")) processor_blocks++;
        for (auto& kv : block) if (!first.count(kv.first)) first[kv.first] = kv.second;
        if (block.count("cpu MHz")) { mhz_sum += atof(block["cpu MHz"].c_str()); mhz_count++; }
        if (block.count("physical id")) socket_ids.insert(block["physical id"]);
        if (block.count("physical id") && block.count("core id"))
            core_ids.insert({block["physical id"], block["core id"]});
        if (block.count("cpu cores")) cpu_cores_field = toInt(block["cpu cores"], 0);
        block.clear();
    };
    while (getline(f, line)) {
        if (trim(line).empty()) { flush(); continue; }
        size_t p = line.find(':');
        if (p == string::npos) continue;
        block[trim(line.substr(0, p))] = trim(line.substr(p + 1));
    }
    flush();

    auto field = [&](const char* k) -> string {
        auto it = first.find(k);
        return it == first.end() ? "" : it->second;
    };

    vendor = field("vendor_id");
    if (vendor.empty()) vendor = field("CPU implementer");
    model_name = field("model name");
    if (model_name.empty()) model_name = field("Hardware");
    if (model_name.empty()) model_name = field("Model");
    if (model_name.empty()) model_name = field("uarch");
    family = toInt(field("cpu family"));
    model = toInt(field("model"));
    stepping = toInt(field("stepping"));
    microcode = field("microcode");
    bogomips = atof(field("bogomips").c_str());
    if (bogomips == 0) bogomips = atof(field("BogoMIPS").c_str());
    if (mhz_count) current_mhz = mhz_sum / mhz_count;

    string fl = field("flags");
    if (fl.empty()) fl = field("Features");
    flags = splitWords(fl);

    const char* extra_keys[] = {"address sizes", "clflush size", "cache_alignment", "cache size",
                                "isa", "mmu", "uarch", "CPU implementer", "CPU architecture",
                                "CPU variant", "CPU part", "CPU revision", "Hardware", "Model"};
    for (const char* k : extra_keys) {
        string v = field(k);
        if (!v.empty()) extra.push_back({k, v});
    }

    // topology
    long conf = sysconf(_SC_NPROCESSORS_CONF);
    logical_cores = processor_blocks ? processor_blocks : (conf > 0 ? (int)conf : online_cores);
    sockets = (int)socket_ids.size();
    if (!core_ids.empty()) physical_cores = (int)core_ids.size();
    else if (cpu_cores_field > 0) physical_cores = cpu_cores_field * max(1, sockets);
    else physical_cores = logical_cores;
    if (sockets == 0) sockets = 1;
    if (physical_cores > 0) threads_per_core = max(1, logical_cores / physical_cores);
    for (int i = 0; dirExists("/sys/devices/system/node/node" + to_string(i)); i++) numa_nodes++;
}

void CpuSpecs::readFrequency() {
    // sysfs values are in kHz
    long v;
    if (readLong("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", v)) max_mhz = v / 1000.0;
    if (readLong("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_min_freq", v)) min_mhz = v / 1000.0;
    if (current_mhz == 0 && readLong("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", v))
        current_mhz = v / 1000.0;
    readFile("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", governor);
}

void CpuSpecs::readCaches() {
    for (int i = 0; i < 16; i++) {
        string base = "/sys/devices/system/cpu/cpu0/cache/index" + to_string(i) + "/";
        string lvl, type, size, line, ways, sets, shared;
        if (!readFile(base + "level", lvl)) break;
        readFile(base + "type", type);
        readFile(base + "size", size);
        readFile(base + "coherency_line_size", line);
        readFile(base + "ways_of_associativity", ways);
        readFile(base + "number_of_sets", sets);
        readFile(base + "shared_cpu_list", shared);

        CacheInfo c;
        c.level = toInt(lvl, 0);
        c.type = type;
        c.size_kb = parseSizeKB(size);
        c.line_size = toInt(line, 0);
        c.ways = toInt(ways, 0);
        c.sets = toInt(sets, 0);
        c.shared_with = shared;
        caches.push_back(c);
    }
    if (!cache_line_bytes)
        for (auto& c : caches) if (c.line_size) { cache_line_bytes = c.line_size; break; }
}

// On x86, use the CPUID instruction to fill any gaps (or everything, when /proc is unavailable).
void CpuSpecs::readCpuid() {
#ifdef CPUSPECS_X86
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (!__get_cpuid(0, &a, &b, &c, &d)) return;
    unsigned max_leaf = a;
    set<string> cpuid_flags;

    char vend[13];
    memcpy(vend, &b, 4); memcpy(vend + 4, &d, 4); memcpy(vend + 8, &c, 4);
    vend[12] = 0;
    if (vendor.empty()) vendor = vend;

    if (__get_cpuid(1, &a, &b, &c, &d)) {
        unsigned base_fam = (a >> 8) & 0xf, base_mod = (a >> 4) & 0xf;
        int fam = (int)base_fam, mod = (int)base_mod;
        if (base_fam == 0xf) fam += (a >> 20) & 0xff;
        if (base_fam == 0x6 || base_fam == 0xf) mod += (int)(((a >> 16) & 0xf) << 4);
        if (family < 0) family = fam;
        if (model < 0) model = mod;
        if (stepping < 0) stepping = (int)(a & 0xf);
        if (!cache_line_bytes) cache_line_bytes = (int)(((b >> 8) & 0xff) * 8);   // CLFLUSH line size

        struct F { unsigned reg; int bit; const char* name; };
        const F ed[] = {{d, 25, "sse"}, {d, 26, "sse2"}};
        const F ec[] = {{c, 0, "pni"}, {c, 1, "pclmulqdq"}, {c, 9, "ssse3"}, {c, 12, "fma"},
                        {c, 19, "sse4_1"}, {c, 20, "sse4_2"}, {c, 22, "movbe"}, {c, 23, "popcnt"},
                        {c, 25, "aes"}, {c, 26, "xsave"}, {c, 28, "avx"}, {c, 29, "f16c"},
                        {c, 30, "rdrand"}, {c, 31, "hypervisor"}};
        for (auto& f : ed) if ((f.reg >> f.bit) & 1) cpuid_flags.insert(f.name);
        for (auto& f : ec) if ((f.reg >> f.bit) & 1) cpuid_flags.insert(f.name);
    }
    if (max_leaf >= 7 && __get_cpuid_count(7, 0, &a, &b, &c, &d)) {
        struct F { unsigned reg; int bit; const char* name; };
        const F eb[] = {{b, 3, "bmi1"}, {b, 5, "avx2"}, {b, 8, "bmi2"}, {b, 16, "avx512f"},
                        {b, 17, "avx512dq"}, {b, 18, "rdseed"}, {b, 19, "adx"}, {b, 28, "avx512cd"},
                        {b, 29, "sha_ni"}, {b, 30, "avx512bw"}, {b, 31, "avx512vl"}};
        for (auto& f : eb) if ((f.reg >> f.bit) & 1) cpuid_flags.insert(f.name);
    }
    if (model_name.empty() && __get_cpuid_max(0x80000000, nullptr) >= 0x80000004) {
        char brand[49] = {0};
        for (unsigned i = 0; i < 3; i++) {
            __get_cpuid(0x80000002 + i, &a, &b, &c, &d);
            memcpy(brand + 16 * i, &a, 4);      memcpy(brand + 16 * i + 4, &b, 4);
            memcpy(brand + 16 * i + 8, &c, 4);  memcpy(brand + 16 * i + 12, &d, 4);
        }
        model_name = trim(brand);
    }
    if (flags.empty()) flags.assign(cpuid_flags.begin(), cpuid_flags.end());
    if (architecture.empty()) {
#ifdef __x86_64__
        architecture = "x86_64";
#else
        architecture = "i686";
#endif
    }
#endif
}


// Getters
const string& CpuSpecs::getVendor() const { return vendor; }
const string& CpuSpecs::getModelName() const { return model_name; }
const string& CpuSpecs::getArchitecture() const { return architecture; }
const string& CpuSpecs::getMicrocode() const { return microcode; }
int CpuSpecs::getFamily() const { return family; }
int CpuSpecs::getModel() const { return model; }
int CpuSpecs::getStepping() const { return stepping; }
bool CpuSpecs::isVirtualized() const { return virtualized; }

int CpuSpecs::getSockets() const { return sockets; }
int CpuSpecs::getPhysicalCores() const { return physical_cores; }
int CpuSpecs::getLogicalCores() const { return logical_cores; }
int CpuSpecs::getOnlineCores() const { return online_cores; }
int CpuSpecs::getThreadsPerCore() const { return threads_per_core; }
int CpuSpecs::getNumaNodes() const { return numa_nodes; }

double CpuSpecs::getCurrentMHz() const { return current_mhz; }
double CpuSpecs::getMinMHz() const { return min_mhz; }
double CpuSpecs::getMaxMHz() const { return max_mhz; }
double CpuSpecs::getBogomips() const { return bogomips; }
const string& CpuSpecs::getGovernor() const { return governor; }

const vector<CacheInfo>& CpuSpecs::getCaches() const { return caches; }
const vector<string>& CpuSpecs::getFlags() const { return flags; }
bool CpuSpecs::hasFlag(const string& flag) const {
    return find(flags.begin(), flags.end(), flag) != flags.end();
}

int CpuSpecs::getWordBits() const { return word_bits; }
long CpuSpecs::getPageSize() const { return page_size; }
int CpuSpecs::getCacheLineBytes() const { return cache_line_bytes; }
uint64_t CpuSpecs::getTotalRamBytes() const { return total_ram_bytes; }
const string& CpuSpecs::getByteOrder() const { return byte_order; }
const vector<pair<string, string>>& CpuSpecs::getExtra() const { return extra; }


// Output
void CpuSpecs::printSpecs(ostream& os, bool all_flags) const {
    auto row = [&](const string& k, const string& v) {
        os << "  " << left << setw(20) << k << ": " << v << "\n";
    };
    auto num = [](double v) { ostringstream o; o << fixed << setprecision(2) << v; return o.str(); };
    auto orUnknown = [](const string& v) { return v.empty() ? string("unknown") : v; };

    os << "\n==================== CPU specifications ====================\n";
    row("Model name", orUnknown(model_name));
    row("Vendor", orUnknown(vendor));
    row("Architecture", orUnknown(architecture));
    if (family >= 0)
        row("Family/Model/Step", to_string(family) + " / " + to_string(model) + " / " + to_string(stepping));
    if (!microcode.empty()) row("Microcode", microcode);
    row("Virtualized", virtualized ? "yes (running under a hypervisor)" : "no");

    os << "\n--- Topology ---\n";
    row("Sockets", to_string(sockets));
    row("Physical cores", to_string(physical_cores));
    row("Logical CPUs", to_string(logical_cores) + " (" + to_string(online_cores) + " online)");
    row("Threads per core", to_string(threads_per_core));
    if (numa_nodes) row("NUMA nodes", to_string(numa_nodes));

    os << "\n--- Frequency ---\n";
    if (current_mhz > 0) row("Current (average)", num(current_mhz) + " MHz");
    if (max_mhz > 0)     row("Maximum", num(max_mhz) + " MHz");
    if (min_mhz > 0)     row("Minimum", num(min_mhz) + " MHz");
    if (!governor.empty()) row("Governor", governor);
    if (bogomips > 0)    row("BogoMIPS", num(bogomips));
    if (current_mhz == 0 && max_mhz == 0) row("Frequency", "not reported by this system");

    os << "\n--- Caches (as seen by CPU 0) ---\n";
    if (caches.empty()) {
        os << "  not reported by this system\n";
    } else {
        for (auto& c : caches) {
            ostringstream o;
            o << "L" << c.level << " " << left << setw(12) << c.type << right
              << setw(9) << formatKB(c.size_kb);
            if (c.ways) o << ",  " << c.ways << "-way";
            if (c.line_size) o << ",  " << c.line_size << " B line";
            if (!c.shared_with.empty()) o << ",  shared by CPUs " << c.shared_with;
            os << "  " << o.str() << "\n";
        }
    }

    os << "\n--- Memory and system ---\n";
    row("Total RAM", total_ram_bytes ? formatBytes(total_ram_bytes) : "unknown");
    row("Page size", to_string(page_size) + " B");
    if (cache_line_bytes) row("Cache line", to_string(cache_line_bytes) + " B");
    row("Word size", to_string(word_bits) + "-bit");
    row("Byte order", byte_order);
    for (auto& kv : extra) row(kv.first, kv.second);

    os << "\n--- Features ---\n";
    if (flags.empty()) {
        os << "  none reported\n";
    } else if (all_flags) {
        vector<string> sorted = flags;
        sort(sorted.begin(), sorted.end());
        os << "  " << sorted.size() << " flags:\n  ";
        size_t col = 2;
        for (auto& f : sorted) {
            if (col + f.size() + 1 > 78) { os << "\n  "; col = 2; }
            os << f << ' ';
            col += f.size() + 1;
        }
        os << "\n";
    } else {
        const char* notable[] = {"sse", "sse2", "pni", "ssse3", "sse4_1", "sse4_2", "avx", "avx2", "fma",
                                 "avx512f", "avx512bw", "avx512vl", "aes", "pclmulqdq", "sha_ni", "bmi1",
                                 "bmi2", "popcnt", "rdrand", "rdseed", "vmx", "svm", "hypervisor",
                                 "neon", "asimd", "sve", "sve2", "crc32", "atomics", "fp", "fphp"};
        string line;
        int shown = 0;
        for (const char* n : notable) if (hasFlag(n)) { line += string(n) + " "; shown++; }
        if (shown) os << "  Notable: " << line << "\n";
        os << "  Total flags: " << flags.size() << "  (run with --flags to list all)\n";
    }
    os << "============================================================\n";
}

string CpuSpecs::toJson() const {
    ostringstream o;
    auto str = [&](const char* k, const string& v) {
        o << "  \"" << k << "\": \"" << jsonEscape(v) << "\",\n";
    };
    auto num = [&](const char* k, double v) {
        o << "  \"" << k << "\": " << v << ",\n";
    };
    o << fixed << setprecision(3);
    o << "{\n";
    str("model_name", model_name); str("vendor", vendor); str("architecture", architecture);
    num("family", family); num("model", model); num("stepping", stepping);
    str("microcode", microcode);
    o << "  \"virtualized\": " << (virtualized ? "true" : "false") << ",\n";
    num("sockets", sockets); num("physical_cores", physical_cores);
    num("logical_cpus", logical_cores); num("online_cpus", online_cores);
    num("threads_per_core", threads_per_core); num("numa_nodes", numa_nodes);
    num("current_mhz", current_mhz); num("max_mhz", max_mhz); num("min_mhz", min_mhz);
    num("bogomips", bogomips); str("governor", governor);
    num("total_ram_bytes", (double)total_ram_bytes); num("page_size", (double)page_size);
    num("cache_line_bytes", cache_line_bytes); num("word_bits", word_bits);
    str("byte_order", byte_order);

    o << "  \"caches\": [";
    for (size_t i = 0; i < caches.size(); i++) {
        auto& c = caches[i];
        o << (i ? ",\n    " : "\n    ") << "{\"level\": " << c.level << ", \"type\": \"" << jsonEscape(c.type)
          << "\", \"size_kb\": " << c.size_kb << ", \"line_bytes\": " << c.line_size << ", \"ways\": " << c.ways
          << ", \"sets\": " << c.sets << ", \"shared_cpus\": \"" << jsonEscape(c.shared_with) << "\"}";
    }
    o << (caches.empty() ? "],\n" : "\n  ],\n");

    o << "  \"extra\": {";
    for (size_t i = 0; i < extra.size(); i++)
        o << (i ? ", " : "") << "\"" << jsonEscape(extra[i].first) << "\": \"" << jsonEscape(extra[i].second) << "\"";
    o << "},\n  \"flags\": [";
    for (size_t i = 0; i < flags.size(); i++) o << (i ? ", " : "") << "\"" << jsonEscape(flags[i]) << "\"";
    o << "]\n}\n";
    return o.str();
}