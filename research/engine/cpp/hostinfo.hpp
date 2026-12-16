#pragma once
// usable_cpus(): the CPUs this container may really use, the C++ twin of research/hostinfo.py's usable_cpus.
// std::thread::hardware_concurrency() reports the HOST inside Docker; this reads the affinity mask (cpuset) and cuts
// it to the cgroup CPU quota (v2 cpu.max, v1 cfs quota / period), so a default pool never oversubscribes the container.
#include <sched.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <string>
#include <thread>

namespace crucible {

inline double cgroup_cpu_quota() {  // CPUs' worth of quota, or 0 when there is none
    std::ifstream v2("/sys/fs/cgroup/cpu.max");
    std::string q, p;
    if (v2 >> q >> p) return q == "max" ? 0.0 : std::stod(q) / std::stod(p);
    for (const char* dir : {"/sys/fs/cgroup/cpu/", "/sys/fs/cgroup/cpu,cpuacct/"}) {
        std::ifstream fq(std::string(dir) + "cpu.cfs_quota_us"), fp(std::string(dir) + "cpu.cfs_period_us");
        long long qq = 0, pp = 0;
        if (fq >> qq && fp >> pp && qq > 0 && pp > 0) return static_cast<double>(qq) / static_cast<double>(pp);
    }
    return 0.0;
}

inline int usable_cpus() {
    int n = 0;
    cpu_set_t cs;
    CPU_ZERO(&cs);
    if (sched_getaffinity(0, sizeof cs, &cs) == 0) n = CPU_COUNT(&cs);
    if (n <= 0) n = static_cast<int>(std::thread::hardware_concurrency());
    const double q = cgroup_cpu_quota();
    if (q > 0) n = std::min(n, std::max(1, static_cast<int>(std::floor(q))));
    return std::max(1, n);
}

}  // namespace crucible
