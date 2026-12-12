#pragma once
#include <unistd.h>
#include <stdlib.h>
#include <cstring>
#include <new>
#include <vector>
#include <iostream>
#include <iomanip>
#include "lci.hpp"

#define LARGE_MESSAGE_SIZE (1 << 13)	//8KB
#define MIN_MESSAGE_SIZE 1
#define MAX_MESSAGE_SIZE (1 << 20) //1MB
#define MESSAGE_SIZE_INCR 2
#define MESSAGE_STEPS 21
#define VERIFY_ITER 5

enum class TEST {
	PUT_LATENCY,	// 0
	GET_LATENCY		// 1
};


/** ===================================================================================
 * @brief	Byte buffer that peers can access w/ RMA put/get.
==================================================================================== */
class rma_buffer_t {
	public:
		explicit rma_buffer_t(size_t size) : m_rmrs(lci::get_rank_n()) {
			//byte buffer must be page-aligned
			void* p = nullptr;
			if(posix_memalign(&p, 4096, size) != 0) {
				throw std::bad_alloc();
			}
			m_data = static_cast<char*>(p);

			std::memset(m_data, 0, size);
			
			//register local Memory Region
			m_mr = lci::register_memory(m_data, size);

			//Remote Memory Region: handle for peers to access memory region
			lci::rmr_t rmr = lci::get_rmr(m_mr);

			//collective call to share remote keys. rmr[r] holds rank r key.
			lci::allgather(&rmr, m_rmrs.data(), sizeof(rmr));
		}

		~rma_buffer_t(){
			lci::barrier();
			lci::deregister_memory(&m_mr);
    		free(m_data);
		}

		rma_buffer_t(const rma_buffer_t&) = delete; //NO copy constructor
		rma_buffer_t& operator=(const rma_buffer_t&) = delete; //NO overwrite w/ copy

		//local start addr of buffer
		char* data() { return m_data; }

		//local memory registration handle
		lci::mr_t mr() const { return m_mr; }

		//remote memory region: access the buffer on rank r
		lci::rmr_t rmr(int rank) const { return m_rmrs[rank]; }
	
	private:
		char* m_data = nullptr; //memory data
		lci::mr_t m_mr;
		std::vector<lci::rmr_t> m_rmrs;

};

/** ===================================================================================
 * @brief	Number of timed repetitions. From 1B – 8KB, 10,000x. Over 8KB, 1,000x.
 * @param	size	Size of message.
 * @return	Number of iterations.
==================================================================================== */
inline size_t get_iterations(size_t size){
	if(size > LARGE_MESSAGE_SIZE) {
		// return size_t(500);	//for testing
		return size_t(1000);
	}
	// return size_t(1000);	//for testing
	return size_t(10000);
}

/** ===================================================================================
 * @brief	Number of untimed warm-ups (200). Previously: from 1B – 8KB, 100x. Over
 * 			8KB, 10x.
 * @param	size	Size of message.
 * @return	Number of warm-ups.
==================================================================================== */
inline size_t get_skips(size_t size){
	return size_t(200);

	//previous settings
	// if(size > LARGE_MESSAGE_SIZE) {
	// 	return size_t(10);
	// }
	// return size_t(100);
}

/** ===================================================================================
 * @brief	Pretty-print results.
==================================================================================== */
inline void pretty_print(const std::array<double, MESSAGE_STEPS>& arr, TEST test,
		int m_size) {
	size_t s = 0;
	std::string op_name = "Put";
	
	if(test == TEST::GET_LATENCY) op_name = "Get";

	std::cout << "# Size\t\tAvg " << op_name << " Latency (us)\n";

	size_t min_message_size, max_message_size;
	if(m_size != -1) {
		min_message_size = m_size;
		max_message_size = m_size;
	} else {
		min_message_size = MIN_MESSAGE_SIZE;
		max_message_size = MAX_MESSAGE_SIZE;
	}
	for(size_t size = min_message_size; size <= max_message_size;
			size *= MESSAGE_SIZE_INCR) {
		std::cout << std::left;
		std::cout << std::setw(20) << size
				  << std::setw(12) << std::fixed << std::setprecision(2)
				  << arr[s] << "\n";
		s++;
	}
	std::cout << std::endl << std::flush;
}

