#include <iostream>
#include <vector>
#include <list>
#include <cmath>
#include <algorithm>
#include <cstdio>
#include <climits>
#include <fstream>
#include <sstream>
#include <string>

struct Line {
    bool valid;
    bool dirty;
    unsigned int tag;
    unsigned int phys_page;
    unsigned int last_used;

    Line() {
        valid = false;
        dirty = false;
        tag = 0u;
        phys_page = 0u;
        last_used = 0u;
    }
};

struct Config {
    int tlbSets = 0;
    int tlbAssoc = 0;
    int virtPages = 0;
    int physPages = 0;
    int pageSize = 0;
    int dcSets = 0;
    int dcAssoc = 0;
    int dcLineSize = 0;
    bool dcWriteThrough = false;
    int l2Sets = 0;
    int l2Assoc = 0;
    int l2LineSize = 0;
    bool l2WriteThrough = false;
    bool useVirtualAddr = false;
    bool useTLB = false;
    bool useL2 = false;
};

// compute log2
int int_log2(int n) {
    if (n <= 0) return 0;
    int result = 0;
    int value = n;
    while (value > 1) {
        value = value >> 1;
        result = result + 1;
    }
    return result;
}

bool parseConfig(const std::string& filename, Config& cfg) {
    std::ifstream in(filename);
    if (!in.is_open()) {
        std::cerr << "Error: cannot open config file " << filename << "\n";
        return false;
    }

    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;

        std::stringstream ss(line);
        std::string key, colon, value;
        if (!(ss >> key))
            continue;

        if (key == "Number") {
            std::string temp;
            ss >> temp; 
        }

        if (line.find("Data TLB configuration") != std::string::npos) continue;
        if (line.find("Page Table configuration") != std::string::npos) continue;
        if (line.find("Data Cache configuration") != std::string::npos) continue;
        if (line.find("L2 Cache configuration") != std::string::npos) continue;

        if (line.find("Number of sets:") != std::string::npos && cfg.tlbSets == 0)
            cfg.tlbSets = std::stoi(line.substr(line.find(":") + 1));
        else if (line.find("Set size:") != std::string::npos && cfg.tlbAssoc == 0)
            cfg.tlbAssoc = std::stoi(line.substr(line.find(":") + 1));
        else if (line.find("Number of virtual pages:") != std::string::npos)
            cfg.virtPages = std::stoi(line.substr(line.find(":") + 1));
        else if (line.find("Number of physical pages:") != std::string::npos)
            cfg.physPages = std::stoi(line.substr(line.find(":") + 1));
        else if (line.find("Page size:") != std::string::npos)
            cfg.pageSize = std::stoi(line.substr(line.find(":") + 1));
        else if (line.find("Data Cache configuration") != std::string::npos) continue;
        else if (line.find("Write through/no write allocate:") != std::string::npos) {
            std::string val = line.substr(line.find(":") + 1);
            cfg.dcWriteThrough = (val.find("y") != std::string::npos);
        }
        else if (line.find("L2 Cache configuration") != std::string::npos) continue;
        else if (line.find("Write through/no write allocate: n") != std::string::npos) {
            cfg.l2WriteThrough = false;
        }
        else if (line.find("Virtual addresses:") != std::string::npos)
            cfg.useVirtualAddr = (line.find("y") != std::string::npos);
        else if (line.find("TLB:") != std::string::npos)
            cfg.useTLB = (line.find("y") != std::string::npos);
        else if (line.find("L2 cache:") != std::string::npos)
            cfg.useL2 = (line.find("y") != std::string::npos);
        else if (line.find("Number of sets:") != std::string::npos) {
            if (cfg.dcSets == 0)
                cfg.dcSets = std::stoi(line.substr(line.find(":") + 1));
            else
                cfg.l2Sets = std::stoi(line.substr(line.find(":") + 1));
        } else if (line.find("Set size:") != std::string::npos) {
            if (cfg.dcAssoc == 0)
                cfg.dcAssoc = std::stoi(line.substr(line.find(":") + 1));
            else
                cfg.l2Assoc = std::stoi(line.substr(line.find(":") + 1));
        } else if (line.find("Line size:") != std::string::npos) {
            if (cfg.dcLineSize == 0)
                cfg.dcLineSize = std::stoi(line.substr(line.find(":") + 1));
            else
                cfg.l2LineSize = std::stoi(line.substr(line.find(":") + 1));
        }
    }

    in.close();
    return true;
}

// --------------- Cache ---------------
class Cache {
private:
    int numSets;
    int numWays;
    int lineSize;
    int indexBits;
    int offsetBits;
    std::vector< std::vector<Line> > cacheTable;
    Cache* nextLevel;
    bool writeThrough;

public:
    unsigned int hits;
    unsigned int misses;
    unsigned int mainMemoryAccesses;

    Cache(int sets, int ways, int lineSizeParam, bool wt, Cache* next)
    {
        numSets = sets;
        numWays = ways;
        lineSize = lineSizeParam;
        writeThrough = wt;
        nextLevel = next;

        hits = 0u;
        misses = 0u;
        mainMemoryAccesses = 0u;

        indexBits = int_log2(numSets);
        offsetBits = int_log2(lineSize);

        cacheTable.clear();
        for (int i = 0; i < numSets; ++i) {
            std::vector<Line> setLines;
            for (int j = 0; j < numWays; ++j) {
                Line l;
                setLines.push_back(l);
            }
            cacheTable.push_back(setLines);
        }
    }

    // returns "hit" or "miss" 
    std::string access(unsigned int address, bool isWrite,
                       unsigned int& accessTime,
                       unsigned int& tagOut,
                       unsigned int& indexOut)
    {
        // increment time
        accessTime = accessTime + 1u;

        // compute index and tag
        unsigned int shifted = address >> offsetBits;
        unsigned int indexMask = 0;
        if (indexBits > 0) {
            indexMask = (1u << indexBits) - 1u;
        } else {
            indexMask = 0u;
        }
        indexOut = shifted & indexMask;
        tagOut = address >> (offsetBits + indexBits);

        // reference the set
        std::vector<Line>& currentSet = cacheTable[indexOut];

        // search for hit
        for (size_t i = 0; i < currentSet.size(); ++i) {
            Line& line = currentSet[i];
            if (line.valid && line.tag == tagOut) {
                // hit
                hits = hits + 1u;
                line.last_used = accessTime;

                if (isWrite) {
                    if (writeThrough) {
                        unsigned int dummyTag = 0;
                        unsigned int dummyIndex = 0;
                        if (nextLevel != nullptr) {
                            nextLevel->access(address, true, accessTime, dummyTag, dummyIndex);
                        } else {
                            mainMemoryAccesses = mainMemoryAccesses + 1u;
                        }
                    } else {
                        line.dirty = true;
                    }
                }

                return std::string("hit");
            }
        }

        // miss path
        misses = misses + 1u;

        if (isWrite && writeThrough) {
            // write-through: write to next level immediately
            unsigned int dummyTag = 0;
            unsigned int dummyIndex = 0;
            if (nextLevel != nullptr) {
                nextLevel->access(address, true, accessTime, dummyTag, dummyIndex);
            } else {
                mainMemoryAccesses = mainMemoryAccesses + 1u;
            }
        } else {
            // read from next level 
            unsigned int dummyTag = 0;
            unsigned int dummyIndex = 0;
            if (nextLevel != nullptr) {
                nextLevel->access(address, false, accessTime, dummyTag, dummyIndex);
            } else {
                mainMemoryAccesses = mainMemoryAccesses + 1u;
            }

            // find an invalid line to replace 
            Line* replaceLine = nullptr;
            for (size_t i = 0; i < currentSet.size(); ++i) {
                if (!currentSet[i].valid) {
                    replaceLine = &currentSet[i];
                    break;
                }
            }

            // if no invalid line, pick least recently used manually
            if (replaceLine == nullptr) {
                unsigned int leastUsedVal = UINT_MAX;
                int leastIndex = -1;
                for (size_t i = 0; i < currentSet.size(); ++i) {
                    if (currentSet[i].last_used < leastUsedVal) {
                        leastUsedVal = currentSet[i].last_used;
                        leastIndex = static_cast<int>(i);
                    }
                }
                if (leastIndex >= 0) {
                    replaceLine = &currentSet[leastIndex];
                } else {
                    // choose first line (should not happen)
                    replaceLine = &currentSet[0];
                }
            }

            // if replacing a valid dirty line and write-back, write it out
            if (replaceLine->valid && replaceLine->dirty && !writeThrough) {
                unsigned int evictedAddr = (replaceLine->tag << (indexBits + offsetBits)) | (indexOut << offsetBits);
                if (nextLevel != nullptr) {
                    unsigned int dummyTag2 = 0;
                    unsigned int dummyIndex2 = 0;
                    nextLevel->access(evictedAddr, true, accessTime, dummyTag2, dummyIndex2);
                } else {
                    mainMemoryAccesses = mainMemoryAccesses + 1u;
                }
            }

            // fill replacement line
            replaceLine->valid = true;
            replaceLine->tag = tagOut;
            replaceLine->last_used = accessTime;
            replaceLine->dirty = (isWrite && !writeThrough);
        }

        return std::string("miss");
    }
};

// ------------------- Page Table --------------
class PageTable {
private:
    int totalVirtualPages;
    int totalPhysicalPages;
    std::vector<Line> pageEntries;        // reuse Line struct for page entry fields
    std::list<unsigned int> freePages;
    std::vector<unsigned int> pageLRU;
    std::vector<int> physToVirtMap;

public:
    unsigned int hits;
    unsigned int faults;
    unsigned int diskAccesses;

    PageTable(int virtPages, int physPages)
    {
        totalVirtualPages = virtPages;
        totalPhysicalPages = physPages;

        hits = 0u;
        faults = 0u;
        diskAccesses = 0u;

        pageEntries.clear();
        for (int i = 0; i < totalVirtualPages; ++i) {
            Line entry;
            pageEntries.push_back(entry);
        }

        freePages.clear();
        for (int i = 0; i < totalPhysicalPages; ++i) {
            freePages.push_back(static_cast<unsigned int>(i));
        }

        pageLRU.clear();
        for (int i = 0; i < totalPhysicalPages; ++i) {
            pageLRU.push_back(0u);
        }

        physToVirtMap.clear();
        for (int i = 0; i < totalPhysicalPages; ++i) {
            physToVirtMap.push_back(-1);
        }
    }

    // returns "hit" or "miss"; evictedVPN is set to -1 when nothing evicted
    std::string translate(unsigned int vpn, unsigned int& ppn,
                          unsigned int& accessTime, int& evictedVPN)
    {
        evictedVPN = -1;
        accessTime = accessTime + 1u;

        if (pageEntries[vpn].valid) {
            hits = hits + 1u;
            ppn = pageEntries[vpn].phys_page;
            pageLRU[ppn] = accessTime;
            return std::string("hit");
        }

        faults = faults + 1u;
        diskAccesses = diskAccesses + 1u;

        if (!freePages.empty()) {
            unsigned int allocated = freePages.front();
            freePages.pop_front();
            ppn = allocated;
        } else {
            // pick least recently used physical page manually
            unsigned int leastVal = UINT_MAX;
            int leastIndex = -1;
            for (int i = 0; i < totalPhysicalPages; ++i) {
                if (pageLRU[i] < leastVal) {
                    leastVal = pageLRU[i];
                    leastIndex = i;
                }
            }
            ppn = static_cast<unsigned int>(leastIndex);
            evictedVPN = physToVirtMap[ppn];
            if (evictedVPN >= 0) {
                pageEntries[evictedVPN].valid = false;
            }
        }

        pageEntries[vpn].valid = true;
        pageEntries[vpn].phys_page = ppn;
        physToVirtMap[ppn] = static_cast<int>(vpn);
        pageLRU[ppn] = accessTime;

        return std::string("miss");
    }
};

// ------------------- TLB ------------
class TLB {
private:
    int numSets;
    int numWays;
    int indexBits;
    std::vector< std::vector<Line> > tlbTable;

public:
    unsigned int hits;
    unsigned int misses;

    TLB(int sets, int ways) {
        numSets = sets;
        numWays = ways;
        hits = 0u;
        misses = 0u;

        indexBits = int_log2(numSets);

        tlbTable.clear();
        for (int i = 0; i < numSets; ++i) {
            std::vector<Line> setLines;
            for (int j = 0; j < numWays; ++j) {
                Line l;
                setLines.push_back(l);
            }
            tlbTable.push_back(setLines);
        }
    }

    bool lookup(unsigned int vpn, unsigned int& ppn, unsigned int& accessTime,
                unsigned int& tagOut, unsigned int& indexOut)
    {
        accessTime = accessTime + 1u;

        unsigned int indexMask = 0;
        if (indexBits > 0) {
            indexMask = (1u << indexBits) - 1u;
        } else {
            indexMask = 0u;
        }
        indexOut = vpn & indexMask;
        tagOut = vpn >> indexBits;

        std::vector<Line>& setRef = tlbTable[indexOut];

        for (size_t i = 0; i < setRef.size(); ++i) {
            Line& entry = setRef[i];
            if (entry.valid && entry.tag == tagOut) {
                hits = hits + 1u;
                entry.last_used = accessTime;
                ppn = entry.phys_page;
                return true;
            }
        }

        misses = misses + 1u;
        return false;
    }

    void insert(unsigned int vpn, unsigned int ppn, unsigned int& accessTime) {
        unsigned int indexMask = 0;
        if (indexBits > 0) {
            indexMask = (1u << indexBits) - 1u;
        } else {
            indexMask = 0u;
        }
        unsigned int index = vpn & indexMask;
        unsigned int tag = vpn >> indexBits;

        std::vector<Line>& setRef = tlbTable[index];

        Line* replace = nullptr;
        for (size_t i = 0; i < setRef.size(); ++i) {
            if (!setRef[i].valid) {
                replace = &setRef[i];
                break;
            }
        }

        if (replace == nullptr) {
            // choose LRU 
            unsigned int leastVal = UINT_MAX;
            int leastIndex = -1;
            for (size_t i = 0; i < setRef.size(); ++i) {
                if (setRef[i].last_used < leastVal) {
                    leastVal = setRef[i].last_used;
                    leastIndex = static_cast<int>(i);
                }
            }
            if (leastIndex >= 0) replace = &setRef[leastIndex];
            else replace = &setRef[0];
        }

        replace->valid = true;
        replace->tag = tag;
        replace->phys_page = ppn;
        replace->last_used = accessTime;
    }

    void invalidate(unsigned int vpn) {
        unsigned int indexMask = 0;
        if (indexBits > 0) {
            indexMask = (1u << indexBits) - 1u;
        } else {
            indexMask = 0u;
        }
        unsigned int index = vpn & indexMask;
        unsigned int tag = vpn >> indexBits;

        std::vector<Line>& setRef = tlbTable[index];
        for (size_t i = 0; i < setRef.size(); ++i) {
            if (setRef[i].valid && setRef[i].tag == tag) {
                setRef[i].valid = false;
            }
        }
    }
};

// ---------------- main ----------
int main() {
    // configuration 
  Config cfg;
if (!parseConfig("trace-copy.config", cfg)) {
    return 1;
}

int pageOffsetBits = int_log2(cfg.pageSize);

TLB tlb(cfg.tlbSets, cfg.tlbAssoc);
PageTable pageTable(cfg.virtPages, cfg.physPages);

Cache* l2Cache = nullptr;
if (cfg.useL2) {
    l2Cache = new Cache(cfg.l2Sets, cfg.l2Assoc, cfg.l2LineSize, cfg.l2WriteThrough, nullptr);
}

Cache dataCache(cfg.dcSets, cfg.dcAssoc, cfg.dcLineSize, cfg.dcWriteThrough, l2Cache);


    // printing
    std::printf("%-8s %-6s %-4s %-6s %-3s %-4s %-4s %-4s %-6s %-3s %-4s %-6s %-3s %-4s\n",
           "Virtual", "Virt.", "Page", "TLB", "TLB", "TLB", "PT", "Phys", "DC", "DC", "DC", "L2", "L2", "L2");
    std::printf("%-8s %-6s %-4s %-6s %-3s %-4s %-4s %-4s %-6s %-3s %-4s %-6s %-3s %-4s\n",
           "Address", "Page #", "Off", "Tag", "Ind", "Res.", "Res.", "Pg #", "Tag", "Ind", "Res.", "Tag", "Ind", "Res.");
    std::printf("\n");

    char accessType;
    char colon;
    unsigned int virtualAddress;

    unsigned int accessTime = 0u;
    unsigned int total_reads = 0u;
    unsigned int total_writes = 0u;

    // input loop
    while (std::cin >> accessType >> colon >> std::hex >> virtualAddress) {
        bool isWrite = false;
        if (accessType == 'W') isWrite = true;

        std::string tlbRes = "-";
        std::string ptRes = "-";
        std::string dcRes = "-";
        std::string l2Res = "-";

        unsigned int vpn = 0u;
        unsigned int pageOffset = 0u;
        unsigned int ppn = 0u;

        unsigned int tlbTag = 0u;
        unsigned int tlbIndex = 0u;

        unsigned int dcTag = 0u;
        unsigned int dcIndex = 0u;

        unsigned int l2Tag = 0u;
        unsigned int l2Index = 0u;

        // compute vpn and offset
        unsigned int mask = 0u;
        if (pageOffsetBits > 0) {
            mask = (1u << pageOffsetBits) - 1u;
        } else {
            mask = 0u;
        }
        pageOffset = virtualAddress & mask;
        vpn = virtualAddress >> pageOffsetBits;

        // TLB lookup
        bool tlbHit = tlb.lookup(vpn, ppn, accessTime, tlbTag, tlbIndex);
        if (tlbHit) {
            tlbRes = "hit";
        } else {
            tlbRes = "miss";
        }

        if (!tlbHit) {
            int evictedVPN = -1;
            ptRes = pageTable.translate(vpn, ppn, accessTime, evictedVPN);
            if (evictedVPN != -1) {
                tlb.invalidate(static_cast<unsigned int>(evictedVPN));
            }
            tlb.insert(vpn, ppn, accessTime);
        }

        unsigned int physicalAddress = (ppn << pageOffsetBits) | pageOffset;

        unsigned int l2HitsBefore = 0u;
        unsigned int l2MissesBefore = 0u;
        if (l2Cache != nullptr) {
            l2HitsBefore = l2Cache->hits;
            l2MissesBefore = l2Cache->misses;
        }

        dcRes = dataCache.access(physicalAddress, isWrite, accessTime, dcTag, dcIndex);

        if (accessType == 'R') total_reads = total_reads + 1u;
        else total_writes = total_writes + 1u;

        if (l2Cache != nullptr) {
            if (l2Cache->hits > l2HitsBefore) l2Res = "hit";
            if (l2Cache->misses > l2MissesBefore) l2Res = "miss";
        }

        if (l2Res != "-") {
            int l2OffsetBits = int_log2(cfg.l2LineSize);
            int l2IndexBits = int_log2(cfg.l2Sets);
            l2Index = (physicalAddress >> l2OffsetBits) & ((1u << l2IndexBits) - 1u);
            l2Tag = physicalAddress >> (l2OffsetBits + l2IndexBits);
        }

        std::printf("%08x %6x %4x %6x %3x %-4s %-4s %4x %6x %3x %-4s %6x %3x %-4s\n",
               virtualAddress, vpn, pageOffset, tlbTag, tlbIndex,
               tlbRes.c_str(), ptRes.c_str(), ppn,
               dcTag, dcIndex, dcRes.c_str(),
               l2Tag, l2Index, l2Res.c_str());
    }

    std::printf("\nSimulation statistics\n");

    unsigned int dtlb_accesses = tlb.hits + tlb.misses;
    std::printf("dtlb hits: %u\n", tlb.hits);
    std::printf("dtlb misses: %u\n", tlb.misses);
    if (dtlb_accesses > 0) {
        double ratio = (double)tlb.hits / (double)dtlb_accesses;
        std::printf("dtlb hitratio: %f\n", ratio);
    }

    unsigned int pt_accesses = pageTable.hits + pageTable.faults;
    std::printf("pt hits: %u\n", pageTable.hits);
    std::printf("pt faults: %u\n", pageTable.faults);
    if (pt_accesses > 0) {
        double pr = (double)pageTable.hits / (double)pt_accesses;
        std::printf("pt hit ratio: %f\n", pr);
    }

    unsigned int dc_accesses = dataCache.hits + dataCache.misses;
    std::printf("dchits: %u\n", dataCache.hits);
    std::printf("dcmisses: %u\n", dataCache.misses);
    if (dc_accesses > 0) {
        double dr = (double)dataCache.hits / (double)dc_accesses;
        std::printf("dchit ratio: %f\n", dr);
    }

    if (l2Cache != nullptr) {
        unsigned int l2_accesses = l2Cache->hits + l2Cache->misses;
        std::printf("L2hits: %u\n", l2Cache->hits);
        std::printf("L2misses: %u\n", l2Cache->misses);
        if (l2_accesses > 0) {
            double lr = (double)l2Cache->hits / (double)l2_accesses;
            std::printf("L2hit ratio: %f\n", lr);
        }
    }

    unsigned int total_accesses = total_reads + total_writes;
    std::printf("Total reads: %u\n", total_reads);
    std::printf("Total writes: %u\n", total_writes);
    if (total_accesses > 0) {
        double rr = (double)total_reads / (double)total_accesses;
        std::printf("Ratio of reads: %f\n", rr);
    }

    unsigned int mem_refs = (l2Cache != nullptr) ? l2Cache->mainMemoryAccesses : dataCache.mainMemoryAccesses;
    std::printf("main memory refs: %u\n", mem_refs);
    std::printf("page table refs: %u\n", pt_accesses);
    std::printf("disk refs: %u\n", pageTable.diskAccesses);

    if (l2Cache != nullptr) {
        delete l2Cache;
        l2Cache = nullptr;
    }

    return 0;
}
