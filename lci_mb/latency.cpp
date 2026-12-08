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

				lci::status_t status;

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				/* OMB has an additional per-iter timer.
				 * We don't use it, but must match overhead. */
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
							// .mr(local.mr()).remote_comp(rcomp)();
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

				lci::status_t status;

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				/* OMB has an additional per-iter timer.
				 * We don't use it, but must match overhead. */
				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}

				do {
					status = lci::post_get_x(1, local.data(), size,
											 sync, 0, remote.rmr(1))
							   .mr(local.mr())();
					lci::progress();
				} while(status.is_retry());

				if(status.is_posted()) {
					while(!lci::sync_test(sync, nullptr)) lci::progress();
				}

				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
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
  * @TODO: per-iteration average like OMB? See chat history.
==================================================================================== */
int main(int argc, char* argv[]) {
	int opt;
	TEST test;
	int test_opt;

	while((opt = getopt(argc, argv, "t:")) != -1) {
		switch(opt) {
			case 't':
				test_opt = std::stoi(optarg);
				break;
			default:
				std::cerr << "Incorrect argument.\n";
				return 1;
		}
	}

	switch(test_opt) {
		case 0:
			test = TEST::PUT_LATENCY;
			break;
		case 1:
			test = TEST::GET_LATENCY;
			break;
		default:
			std::cerr << "Test unselected.\n";
			return 1;
	}

	lci::g_runtime_init();
	int rank = lci::get_rank_me();
	assert(lci::get_rank_n() == 2);

	std::array<double, MESSAGE_STEPS> l_avg;
	l_avg.fill(0);
	if(test == TEST::PUT_LATENCY) {
		put_latency(l_avg);
	} else {
		get_latency(l_avg);
	}

	lci::g_runtime_fina();

	if(rank == 0) {
		pretty_print(l_avg, test);
	}

	return 0;
}

