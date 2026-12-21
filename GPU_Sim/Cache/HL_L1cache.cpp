
#include "HL_L1cache.hpp"

namespace Cache
{

SimulRAM simulram;

// Will return true if tag of address is already in a outstand (in-flight) MSHR or if free MSHR is availble
// Will return false if all MSHRs are busy and none of them match the tag of address
bool HL_L1cache::ScheduleMSHR(uint32_t address, const std::function<void(uint32_t)>& callback, uint8_t& mshr_id)
{
    //uint32_t set_id = (address >> WORDID_NBITS) & SET_MASK;
    uint32_t tag = (address >> (WORDID_NBITS + SET_NBITS)) & TAG_MASK;
    uint32_t block_addr = address & BLOCK_ADDR_MASK;
    
    // Find MSHR_SET of the request
    uint8_t mshr_set = (address >> MSHR_SET_OFFSET) & MSHR_SET_MASK;
    mshr_id = mshr_set;
    
    if (!mshrs[mshr_set].valid)
    {
        // MSHR is empty and ready to accept a new request
        mshrs[mshr_set].valid = 1;
        mshrs[mshr_set].done = 0;
        mshrs[mshr_set].tag = tag;
        mshrs[mshr_set].block_addr = block_addr;
        //mshrs[mshr_set].target_set = set_id;
        
        mshrs[mshr_set].ttl = CACHE_L2_SIMUL_TICKS;
        
        mshrs[mshr_set].num_entries = 1;
        mshrs[mshr_set].entries[0].word_id = address & WORDID_MASK;
        //mshrs[mshr_set].entries[0].subscriber_id = subscriber_id;
        mshrs[mshr_set].entries[0].callback = callback;
        return true;
    }
    else
    {
        // MSHR is already in-use
        // Check if it is waiting for the same cache line
        // (Comparing the tag is not enough: 4 cache sets share one MSHR set, so 4 different lines can have the same tag)
        if (mshrs[mshr_set].block_addr == block_addr)
        {
            // Same cache line, add the request to MSHR entries
            uint8_t num_entries = mshrs[mshr_set].num_entries;
            if (num_entries < MSHR_NUM_WAYS)
            {
                mshrs[mshr_set].entries[num_entries].word_id = address & WORDID_MASK;
                //mshrs[mshr_set].entries[num_entries].subscriber_id = subscriber_id;
                mshrs[mshr_set].entries[num_entries].callback = callback;
                ++mshrs[mshr_set].num_entries;
                return true;
            }
            else
            {
                // All entry spots already in use
                return false;
            }
        }
        else
        {
            // Tag is different, MSHR is busy and cannot accept new request
            return false;
        }
    }
    
    // No valid MSHR to accept this request
    return false;
}

void HL_L1cache::IncomingDataFromRAM(uint32_t block_addr, uint32_t* data, uint8_t mshr_id)
{
    mshrs[mshr_id].valid = 0;
    mshrs[mshr_id].done = 1;
    
    uint32_t set_id = (block_addr >> WORDID_NBITS) & SET_MASK;
    
    uint8_t victim_way = cache.evict[set_id];
    // Next read would happen on the other way
    cache.evict[set_id] ^= 1;
    
    std::memcpy(cache.data[set_id][victim_way], data, CACHE_LINE_SIZE * 4);
    
    uint32_t new_tag = (block_addr >> (WORDID_NBITS + SET_NBITS)) & TAG_MASK;
    cache.tag[set_id][victim_way] = new_tag;
    cache.valid[set_id][victim_way] = 1;
}

bool HL_L1cache::Read(uint32_t address, const std::function<void(uint32_t)>& callback, uint8_t& mshr_set_stalled)
{
    ++cache_analytics.num_requests;
    // Miss-hit detection
    bool hit = false;
    
    uint32_t word_id = address & WORDID_MASK;
    uint32_t set_id = (address >> WORDID_NBITS) & SET_MASK;
    uint32_t tag = (address >> (WORDID_NBITS + SET_NBITS)) & TAG_MASK;
    
    uint8_t hit_way = 0;
    if (cache.tag[set_id][0] == tag && cache.valid[set_id][0])
    {
        hit = true;
        hit_way = 0;
    }
    if (cache.tag[set_id][1] == tag && cache.valid[set_id][1])
    {
        hit = true;
        hit_way = 1;
    }
    
    last_read_hit = hit;
    
    if (hit == true)
    {
        ++cache_analytics.num_hits;
        // Return the data in the cache line
        uint32_t data = cache.data[set_id][hit_way][word_id];
        callback(data);
        return true;
    }
    else // miss
    {
        ++cache_analytics.num_misses;
        
        // Allocate an MSHR for this request
        uint8_t mshr_set = -1;
        bool found_valid_mshr = ScheduleMSHR(address, callback, mshr_set);
        if (!found_valid_mshr)
        {
            mshr_set_stalled = mshr_set;
            return false; // Request failed
        }
        
        // Start a read process from L2 cache
        // NOP
        
        return true;
    }
    
    return false;
}

void HL_L1cache::tick(bool is_stalled)
{
    cache_analytics.total_ticks++;
    if (is_stalled)
        cache_analytics.total_stalled_ticks++;
    
    for (int i = 0; i < MSHR_NUM_SETS; ++i)
    {
        if (mshrs[i].valid && !mshrs[i].done && mshrs[i].ttl > 0)
            cache_analytics.mshr_inuse_ticks[i]++;
    }
    
    // Decrease all TTL of MSHRs
    for (int i = 0; i < MSHR_NUM_SETS; ++i)
    {
        uint8_t mshr_idx = i;
//        uint32_t set_id = i << WORDID_NBITS;
        
        if (mshrs[i].valid)
        {
            --mshrs[i].ttl;
            if (mshrs[i].ttl == 0)
            {
                // MSHR has timed out
                uint32_t block_addr = mshrs[mshr_idx].block_addr;
                
                uint32_t temp_mem_block[CACHE_LINE_SIZE];
                simulram.ReadBlock(block_addr, temp_mem_block, CACHE_LINE_SIZE);
                
                //uint8_t mshr_idx = 0;
                IncomingDataFromRAM(block_addr, temp_mem_block, mshr_idx);
                
                uint32_t cache_set_id = (block_addr >> WORDID_NBITS) & SET_MASK;
                
                // Return the data for every entry
                for (int w = 0; w < mshrs[mshr_idx].num_entries; ++w)
                {
                    uint32_t word_id = mshrs[mshr_idx].entries[w].word_id;
                    uint32_t data = cache.data[cache_set_id][cache.evict[cache_set_id] ^ 1][word_id];
                    mshrs[mshr_idx].entries[w].callback(data);
                }
                
            }
        }
    }
}

}
