#include <unistd.h>
#include <chrono>
#include <assert.h>
#include "lci.hpp"
#include "helper.hpp"

/** ===================================================================================
  * PUT BANDWIDTH.
  * @brief	Overall structure similar to Put Latency (see that code for more comments).
  * 		Bandwidth calculated based on elapsed time and number of puts. Each
  * 		iteration makes a window-size put of multiple messages, which depends on
  * 		message size. Message size sweeps are still the same as latency.
  * 		Local completion; at VERIFY_ITER iterations, check that data has been
  * 		correctly transferred.
  * @param[out]	b		Calculated bandwidth.
  * @param[in]	its		Number of iterations (-1 if default).
  * @param[in]	m_size	Message size (-1 if default).
==================================================================================== */
void put_latency(std::array<double, MESSAGE_STEPS>& bw, int its, int m_size) {
	lci::comp_t sync = lci::alloc_sync(); //local completion handler
	
	lci::barrier();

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

		rma_buffer_t local(size), remote(size);

		size_t n_iters, n_skips;
		n_skips = get_skips(size);
		if(its == -1) {
			n_iters = get_iterations(size);
		} else {
			n_iters = its;
		}

		if(lci::get_rank_me() == 0) { //ORIGIN
			auto t_start = std::chrono::steady_clock::now();
			for(size_t i = 0; i < n_skips + n_iters; i++) {
				if(i == VERIFY_ITER) memset(local.data(), 'x', size);

				lci::status_t status;

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				//additional per-iter timer to match OMB.
				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}

				/* --- Post & Wait ----------------------------------------------------
				 * Meant to mirror MPI_Put (nonblock) + MPI_Win_flush_local (block). */
				do {
					status = lci::post_put_x(1, local.data(), size,
											 sync, 0, remote.rmr(1))
							   .mr(local.mr())();
					lci::progress();
				} while (status.is_retry());

				//block until local completion
				if(status.is_posted()) {
					while(!lci::sync_test(sync, nullptr)) lci::progress();
				}

				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}
				// --------------------------------------------------------------------

				if(i == VERIFY_ITER) lci::barrier();
			} //for iter + warmup

			std::chrono::duration<double, std::micro> total =
				std::chrono::steady_clock::now() - t_start;
		} //if rank 0
		else {
			lci::barrier();
			for(size_t j = 0; j < size; j++) assert(remote.data()[j] == 'x');
		}
	} //for size

	lci::free_comp(&sync);
	lci::barrier();
}

