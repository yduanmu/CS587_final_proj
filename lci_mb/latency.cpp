#include <unistd.h>
#include <chrono>
#include <assert.h>
#include "lci.hpp"
#include "helper.hpp"

/** ===================================================================================
 * PUT LATENCY (no tail latency).
 * @brief	Put latency tests, with local completion. At VERIFY_ITER iterations,
 * 			check that data has been correctly transferred.
 * @param[out]	l_avg	Average measured latency across iterations per size.
 * @param[in]	its		Number of iterations (-1 if default).
 * @param[in]	m_size	Message size in bytes (-1 if default sweep).
==================================================================================== */
void put_bandwidth(std::array<double, MESSAGE_STEPS>& l_avg, int its, int m_size) {
	size_t s = 0;
	lci::comp_t sync = lci::alloc_sync(); //local completion handler
	// lci::comp_t notify = lci::alloc_sync();
	// lci::rcomp_t rcomp = lci::register_rcomp(notify); //remote completion handler

	lci::barrier(); //all ranks register handler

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

		//like OMB, memory registration once per message size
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
				// --------------------------------------------------------------------

				if(i == VERIFY_ITER) lci::barrier();

			} //for iter + warmup

			std::chrono::duration<double, std::micro> total =
				std::chrono::steady_clock::now() - t_start;
			l_avg[s] = total.count() / n_iters;

		} //if rank == 0
		else { //verify remote completion at round 5
			// while(!lci::sync_test(notify, nullptr)) lci::progress(); //rcomp
			lci::barrier();
			for(size_t j = 0; j < size; j++) assert(remote.data()[j] == 'x');
		}

		lci::barrier();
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
 * @param[in]	its		Number of iterations (-1 if default).
 * @param[in]	m_size	Message size in bytes (-1 if default sweep).
==================================================================================== */
void get_latency(std::array<double, MESSAGE_STEPS>& l_avg, int its, int m_size) {
	size_t s = 0;
	lci::comp_t sync = lci::alloc_sync();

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
		} //if rank 0

		lci::barrier();
		s++;
	} //for size

	lci::free_comp(&sync);
}

/** ===================================================================================
  * MAIN.
==================================================================================== */
int main(int argc, char* argv[]) {
	int opt, test_opt, its, msg_opt, m_size;
	TEST test;
	its = -1;
	msg_opt = -1;
	m_size = -1;

	while((opt = getopt(argc, argv, "t:i:m:")) != -1) {
		switch(opt) {
			case 't':
				test_opt = std::stoi(optarg);
				break;
			case 'i':
				its = std::stoi(optarg);
				if(its <= 0) {
					std::cerr << "Must be at least 1 iterations.\n";
					return 1;
				}
				break;
			case 'm':
				msg_opt = std::stoi(optarg);
				break;
			default:
				std::cerr << "Incorrect argument.\n";
				return 1;
		}
	}

	switch(test_opt) {
		case 0:
			test = TEST::PUT;
			break;
		case 1:
			test = TEST::GET;
			break;
		default:
			std::cerr << "Test unselected.\n";
			return 1;
	}

	switch(msg_opt) {
		case 8:	//8 BYTES
			m_size = 8;
			break;
		case 4:	//8KB
			m_size = 1 << 12;
			break;
		case 1: //1MB
			m_size = 1 << 20;
			break;
		default:
			break;
	}

	lci::g_runtime_init();
	int rank = lci::get_rank_me();
	assert(lci::get_rank_n() == 2);

	std::array<double, MESSAGE_STEPS> l_avg;
	l_avg.fill(0);

	if(test == TEST::PUT) {
		put_bandwidth(l_avg, its, m_size);
	} else {
		get_latency(l_avg, its, m_size);
	}

	lci::g_runtime_fina();

	if(rank == 0){
		pretty_print(l_avg, test, m_size);
	}

	return 0;
}

