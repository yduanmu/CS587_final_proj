#include <iostream>
#include <unistd.h>
#include <chrono>
#include "lci.hpp"
#include "helper.hpp"

#define MIN_MESSAGE_SIZE 1
#define MAX_MESSAGE_SIZE 1048576
#define MESSAGE_SIZE_INCR 2

/** ===================================================================================
 * PUT LATENCY (no tail latency).
==================================================================================== */
void put_latency(size_t rank) {
	size_t i;

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {
		//like OMB, memory registration once per message size
		rma_buffer_t local(size), remote(size);

		size_t n_iters = get_iterations(size);
		size_t n_skips = get_skips(size);
		
		if(rank == 0) { //ORIGIN
			for(i = 0; i < n_skips + n_iters; i++) {
				if(i == n_skips) {
					auto t_start = std::chrono::steady_clock::now();
				}

				lci::status_t status;
				lci::comp_t sync;
				do {
					auto op = lci::post_put_x(1, local.data(), size,
							sync, 0, remote.rmr(1)).mr(local.mr())();
					lci::progress();
				} while (status.is_retry());

				if(i == n_skips) {
					auto t_end = std::chrono::steady_clock::now();
				}
			}
		} //if rank == 0
	} //for
	
	lci::barrier();
}

// ====================================================================================
// Main.
// ====================================================================================
int main(int argc, char** args) {
	char hostname[64];
	gethostname(hostname, 64);
	lci::g_runtime_init();
	std::cout << "Hello world from rank " << lci::get_rank_me() << " of "
			<< lci::get_rank_n() << " on " << hostname << std::endl;
	lci::g_runtime_fina();
	return 0;
}

