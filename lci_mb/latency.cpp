#include <unistd.h>
#include <chrono>
#include <assert.h>
#include "lci.hpp"
#include "helper.hpp"

/** ===================================================================================
 * PUT LATENCY (no tail latency).
 * @brief	Put latency tests, with local completion. At VERIFY_ITER iterations,
 * 			check that data has been correctly transferred.
 * @param[in]	rank	LCI rank.
 * @param[out]	l_avg	Average measured latency across iterations per size.
==================================================================================== */
void put_latency(std::array<double, MESSAGE_STEPS>& l_avg) {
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
			for(size_t i = 0; i < n_skips + n_iters; i++) {

				if(i == VERIFY_ITER) memset(local.data(), 'x', size);

				if(i == n_skips) t_start = std::chrono::steady_clock::now();
				lci::status_t status;

				/* --- Post & Wait ----------------------------------------------------
				 * Meant to mirror MPI_Put (nonblock) + MPI_Win_flush_local (block). */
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

/** ===================================================================================
 * GET LATENCY (no tail latency).
 * @brief	Get latency tests. At VERIFY_ITER iterations, check that data has been
 * 			correctly transferred.
 * @param[out]	l_avg	Average measured latency across iterations per size.
==================================================================================== */
void get_latency(std::array<double, MESSAGE_STEPS>& l_avg) {
	size_t s = 0;
	lci::comp_t sync = lci::alloc_sync();

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {

		rma_buffer_t local(size), remote(size);

		size_t n_iters = get_iterations(size);
		size_t n_skips = get_skips(size);

		//rank 1 is Target; barrier so it's ready before any get
		if(lci::get_rank_me() == 1) std::memset(remote.data(), 'x', size);
		lci::barrier();

		if(lci::get_rank_me() == 0) {
			auto t_start = std::chrono::steady_clock::now();
			for(size_t i = 0; i < n_skips + n_iters; i++) {
				//clear earlier results so the check tests this get
				if(i == VERIFY_ITER) std::memset(local.data(), 0, size);

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				lci::status_t status;
				do {
					status = lci::post_get_x(1, local.data(), size,
											 sync, 0, remote.rmr(1))
							   .mr(local.mr())();
					lci::progress();
				} while(status.is_retry());

				if(status.is_posted()) {
					while(!lci::sync_test(sync, nullptr)) lci::progress();
				}

				if(i == VERIFY_ITER) {
					for(size_t j = 0; j < size; j++)
						assert(local.data()[j] == 'x');
				}
			}
			std::chrono::duration<double, std::micro> total =
				std::chrono::steady_clock::now() - t_start;
			l_avg[s] = total.count() / n_iters;
		}
		s++;
	}

	lci::free_comp(&sync);
}

/** ===================================================================================
  * MAIN.
  * @TODO: Get and Put go in different launches via selecting command-line arg.
  * @TODO: per-iteration average like OMB? See chat history.
==================================================================================== */
int main(int argc, char** args) {
	lci::g_runtime_init();
	int rank = lci::get_rank_me();
	assert(lci::get_rank_n() == 2);

	std::array<double, MESSAGE_STEPS> lg_avg;
	lg_avg.fill(0);
	get_latency(lg_avg);

	std::array<double, MESSAGE_STEPS> lp_avg;
	lp_avg.fill(0);
	put_latency(lp_avg);

	lci::g_runtime_fina();

	if(rank == 0) {
		pretty_print(lp_avg, 0);
		pretty_print(lg_avg, 1);
	}

	return 0;
}

