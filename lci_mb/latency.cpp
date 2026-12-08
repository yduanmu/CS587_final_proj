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
void put_latency(std::array<double, MESSAGE_STEPS>& l_avg) {
	size_t i;
	size_t s = 0;
	lci::comp_t sync = lci::alloc_sync(); //local completion handler
	// lci::comp_t notify = lci::alloc_sync();
	// lci::rcomp_t rcomp = lci::register_rcomp(notify); //remote completion handler

	lci::barrier(); //all ranks register handler

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {

		//like OMB, memory registration once per message size
		rma_buffer_t local(size), remote(size);

		size_t n_iters = get_iterations(size);
		size_t n_skips = get_skips(size);

		if(lci::get_rank_me() == 0) { //ORIGIN
			auto t_start = std::chrono::steady_clock::now();
			for(i = 0; i < n_skips + n_iters; i++) {

				if(i == VERIFY_ITER) memset(local.data(), 'x', size);

				if(i == n_skips) t_start = std::chrono::steady_clock::now();
				lci::status_t status;

				/* --- Post & Wait ----------------------------------------------------
				 * Meant to mirror MPI_Put (nonblocking) + MPI_Win_flush (blocking).
				 * MPI_Win_flush ensures remote completion, but "POSTED" and "DONE"
				 * both refer to local completion. Remote completion requires rcomp,
				 * or maybe a barrier on both ranks. */
				do {
					status = lci::post_put_x(1, local.data(), size,
											 sync, 0, remote.rmr(1))
							   .mr(local.mr())();
							// .mr(local.mr()).remote_comp(rcomp)();
					lci::progress();
				} while (status.is_retry());

				//block until local completion
				if(status.is_posted()) {
					while(!lci::sync_test(sync, nullptr)) lci::progress();
				}
				if(i == VERIFY_ITER) lci::barrier();
				// --------------------------------------------------------------------

			} //for iter + warmup

			std::chrono::duration<double, std::micro> total =
				std::chrono::steady_clock::now() - t_start;
			l_avg[s] += total.count() / n_iters;

		} //if rank == 0
		else { //verify remote completion at round 5
			// while(!lci::sync_test(notify, nullptr)) lci::progress(); //rcomp
			lci::barrier();
			for(size_t j = 0; j < size; j++) assert(remote.data()[j] == 'x');
		}

		s++; //increment s for the avg latency array
	} //for size
	
	lci::free_comp(&sync);
	// lci::free_comp(&notify);
	lci::barrier();
}

// ====================================================================================
// Main.
// ====================================================================================
int main(int argc, char** args) {
	lci::g_runtime_init();
	int rank = lci::get_rank_me();
	assert(lci::get_rank_n() == 2);

	std::array<double, MESSAGE_STEPS> l_avg;
	l_avg.fill(0);
	put_latency(l_avg);

	lci::g_runtime_fina();

	if(rank == 0) {
		pretty_print(l_avg);
	}

	return 0;
}

