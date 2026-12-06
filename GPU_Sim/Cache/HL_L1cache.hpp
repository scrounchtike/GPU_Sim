
#ifndef HL_L1cache_hpp
#define HL_L1cache_hpp

#include <cstdint>
#include <functional>

#include "SimulRAM.hpp"

namespace Cache
{

extern SimulRAM simulram;


#define CACHE_LINE_SIZE 16 // 16 elements of 4B, ie. 16 texels

#define CACHE_16K 1
#define CACHE_32K 0

#if CACHE_16K

#define NUM_CACHE_LINES 256
// L1 cache size = 4B * 16/cacheline * 256 cachelines = 16kB
#define CACHE_NUM_WAYS 2 // 2 lines per set
#define CACHE_NUM_SETS 128 // 256 / 2
static_assert(CACHE_NUM_WAYS * CACHE_NUM_SETS == NUM_CACHE_LINES, "Cache lines must equal ways * sets");

#define WORDID_NBITS 4 // 16 words => 4 bits
#define WORDID_MASK 0xF
#define SET_NBITS 7 // 128 sets => 7 bits
#define SET_MASK 0x7F
// RAM Size up to 4GB => 32 bit addressing
#define TAG_NBITS 21 // 32 - 7 - 4 => 21 bits
#define TAG_MASK 0x1FFFFF

#elif CACHE_32K

#define NUM_CACHE_LINES 512
// L1 cache size = 4B * 16/cacheline * 256 cachelines = 16kB
#define CACHE_NUM_WAYS 2 // 2 lines per set
#define CACHE_NUM_SETS 256 // 512 / 2
static_assert(CACHE_NUM_WAYS * CACHE_NUM_SETS == NUM_CACHE_LINES, "Cache lines must equal ways * sets");

#define WORDID_NBITS 4 // 16 words => 4 bits
#define WORDID_MASK 0xF
#define SET_NBITS 8 // 256 sets => 8 bits
#define SET_MASK 0xFF
// RAM Size up to 4GB => 32 bit addressing
#define TAG_NBITS 20 // 32 - 7 - 4 => 21 bits
#define TAG_MASK 0x1FFFFE

#endif

#define BLOCK_ADDR_MASK (~(CACHE_LINE_SIZE - 1))



#define MSHR_NUM_SETS 32
#define MSHR_NUM_WAYS 8
// 16 outstanding requests at a time
    // Ex. 0x6FA79
    // 0110 1111 1  010 0111  1001
    // TAG          SET       WORD
    
    // For the MSHR :
    // 0110 1111 1010 01  11        1001
    // NOT USED           MSHR_SET  NOT USED
#define MSHR_SET_NBITS 5 // 4 sets => 2 bits
#define MSHR_SET_MASK 0x1F
#define MSHR_SET_OFFSET 4
    // Every MHSR_SET maps to 32 (5bits) sets in our cache
    // Every MSHR set can hold up to 4 entries (4 ways)

#define CACHE_L2_SIMUL_TICKS 100 // Cycles for miss to return from L2 cache

struct MSHR
{
    
    bool valid = 0; // Atleast 1 outstanding request (the primary request) is present
    bool done = 0;
    uint32_t tag;
    //uint32_t target_set;
    uint32_t block_addr;
    
    uint32_t ttl = 0;
    
    // Entries
    struct MSHR_Entry
    {
        uint32_t word_id;
//        uint32_t subscriber_id;
        std::function<void(uint32_t)> callback;
    };
    uint8_t num_entries = 0;
    MSHR_Entry entries[MSHR_NUM_WAYS]; // Secondary requests added to entries
};


struct CacheData
{
    uint32_t data[CACHE_NUM_SETS][CACHE_NUM_WAYS][CACHE_LINE_SIZE];
    
    bool valid[CACHE_NUM_SETS][CACHE_NUM_WAYS];
//  bool dirty[NUM_CACHE_LINES];
    //bool evict[CACHE_NUM_SETS][CACHE_NUM_WAYS];
    bool evict[CACHE_NUM_SETS];
    uint16_t tag[CACHE_NUM_SETS][CACHE_NUM_WAYS];
};

class HL_L1cache
{
public:
    
    HL_L1cache()
    {
        std::memset(&cache, 0, sizeof(CacheData));
    }
    
    bool Read(uint32_t address, const std::function<void(uint32_t)>& callback, uint8_t& mshr_set_stalled);
    //bool Write(uint32_t address, uint32_t data);
    void tick(bool is_stalled);
    bool hasOutstanding()
    {
        for (int i = 0; i < MSHR_NUM_SETS; ++i)
        {
            if (mshrs[i].valid)
                return true;
        }
        return false;
    }
    bool isMSHRFree(uint8_t mshr_set)
    {
        return mshrs[mshr_set].valid == 0;
    }
    
    MSHR mshrs[MSHR_NUM_SETS];
    CacheData cache;
    bool last_read_hit = 0;
    
    struct CacheAnalytics
    {
        uint32_t num_requests;
        uint32_t num_hits;
        uint32_t num_misses;
        
        uint32_t total_ticks;
        uint32_t total_stalled_ticks;
        
        uint32_t mshr_inuse_ticks[MSHR_NUM_SETS];
    }
    cache_analytics;
    
    void ResetAnalytics()
    {
        std::memset(&cache_analytics, 0, sizeof(CacheAnalytics));
    }
    
private:
    
    bool ScheduleMSHR(uint32_t address,const std::function<void(uint32_t)>& callback, uint8_t& mshr_id);
    
    void IncomingDataFromRAM(uint32_t block_addr, uint32_t* data, uint8_t mshr_id);
};


}


#endif // !HL_L1cache_hpp
