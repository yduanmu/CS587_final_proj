#include <unistd.h>
#include <chrono>
#include <assert.h>
#include "lci.hpp"
#include "helper.hpp"


/** ===================================================================================
 * PUT LATENCY (no tail latency).
 * @brief	//
 * @param[in]	rank	LCI rank.
 * @param[out]	l_min	Minimum measured latency across iterations per size.
 * @param[out]	l_max	Max of above.
 * @param[out]	l_avg	Avg of above.
==================================================================================== */
void put_latency(std::array<double, MESSAGE_STEPS>& l_min,
				 std::array<double, MESSAGE_STEPS>& l_max,
				 std::array<double, MESSAGE_STEPS>& l_avg) {
	size_t i;
	size_t s = 0;
	lci::comp_t sync = lci::alloc_sync();

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {

		//like OMB, memory registration once per message size
		rma_buffer_t local(size), remote(size);

		size_t n_iters = get_iterations(size);
		size_t n_skips = get_skips(size);
		
		if(lci::get_rank_me() == 0) { //ORIGIN
			for(i = 0; i < n_skips + n_iters; i++) {
				auto t_start = std::chrono::steady_clock::now();

				lci::status_t status;

				/* --- Post & Wait ----------------------------------------------------
				 * Meant to mirror MPI_Put (nonblocking) + MPI_Win_flush (blocking).
				 * MPI_Win_flush ensures remote completion, so to emulate it, we must
				 * wait until a POSTED operation is complete (or if DONE). "Larger"
				 * messages are likely to be POSTED. */
				do {
					status = lci::post_put_x(1, local.data(), size,
							sync, 0, remote.rmr(1)).mr(local.mr())();
					lci::progress();
				} while (status.is_retry());

				//block until remote completion
				if(status.is_posted()) {
					while(!lci::sync_test(sync, nullptr)) {
						lci::progress();
					}
				}
				// --------------------------------------------------------------------

				if(i >= n_skips) {
					auto t_end = std::chrono::steady_clock::now();
					std::chrono::duration<double, std::micro> end = (t_end - t_start);
					double e = end.count();
					if(l_min[s] == -1 || e < l_min[s]) l_min[s] = e;
					if(l_max[s] == -1 || e > l_max[s]) l_max[s] = e;
					l_avg[s] += (e - l_avg[s]) / (i + 1);
				}
			} //for iter + warmup
		} //if rank == 0

		s++; //increment s for the latency arrays
	} //for size
	
	lci::free_comp(&sync);
	lci::barrier();
}

// ====================================================================================
// Main.
// ====================================================================================
int main(int argc, char** args) {
	lci::g_runtime_init();

	std::array<double, MESSAGE_STEPS> l_min, l_max, l_avg;
	l_min.fill(-1);
	l_max.fill(-1);
	l_avg.fill(0);
	put_latency(l_min, l_max, l_avg);

	lci::g_runtime_fina();

	std::cout << "Rank: " << lci::get_rank_me() << "\n";
	pretty_print(l_min, 0);
	pretty_print(l_max, 1);
	pretty_print(l_avg, 2);

	return 0;
}

