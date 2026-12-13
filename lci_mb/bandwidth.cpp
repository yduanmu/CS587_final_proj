#include <unistd.h>
#include <chrono>
#include <assert.h>
#include "lci.hpp"
#include "helper.hpp"

/** ===================================================================================
  * PUT BANDWIDTH.
  * @brief	Overall structure similar to Put Latency (see that code for more comments).
  * 		Bandwidth calculated based on elapsed time and number of puts. Each
  * 		iteration makes a window-size put of multiple messages. Message size sweeps
  * 		are still the same as latency.
  * 		Local completion; at VERIFY_ITER iterations, check that data has been
  * 		correctly transferred.
  * @param[out]	bw		Calculated bandwidth (MB/s).
==================================================================================== */
void put_bandwidth(std::array<double, MESSAGE_STEPS>& bw) {
	size_t s = 0;
	lci::comp_t sync = lci::alloc_counter(); //local completion handler counter
	size_t expected = 0;	//cumulative completions expected on sync
	
	lci::barrier();

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {

		rma_buffer_t local(size * PAYLOAD_SIZE), remote(size * PAYLOAD_SIZE);
		memset(local.data(), 0, size * PAYLOAD_SIZE);

		size_t n_iters, n_skips;
		n_skips = get_skips(size);
		n_iters = get_iterations(size);

		if(lci::get_rank_me() == 0) { //ORIGIN
			auto t_start = std::chrono::steady_clock::now();
			for(size_t i = 0; i < n_skips + n_iters; i++) {
				if(i == VERIFY_ITER) memset(local.data(), 'x', size * PAYLOAD_SIZE);

				lci::status_t status;

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				//additional per-iter timer to match OMB.
				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}

				// --- Post & Wait ----------------------------------------------------
				for(size_t j = 0; j < PAYLOAD_SIZE; j++) {
					do {
						status = lci::post_put_x(1, (char*)local.data() + j*size, size,
												 sync, size*j, remote.rmr(1))
								   .mr(local.mr())();
						lci::progress();
					} while (status.is_retry());
					if(status.is_posted()) expected++;
				}

				//once PAYLOAD worth of messages sent, block until local completion
				while(expected > lci::counter_get(sync)) {
					lci::progress();
				}

				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}
				// --------------------------------------------------------------------

				if(i == VERIFY_ITER) lci::barrier();
			} //for iter + warmup

			std::chrono::duration<double> total =
				std::chrono::steady_clock::now() - t_start;
			bw[s] = (size / 1e6 * n_iters * PAYLOAD_SIZE) / total.count();
		} //if rank 0
		else {
			lci::barrier();
			const unsigned char* r = (const unsigned char*)remote.data();
			for (size_t j = 0; j < PAYLOAD_SIZE; j++) {          //slice j = put j
				for (size_t k = 0; k < size; k++) {
					if (r[j * size + k] != 'x') {
						abort();
					}
				}
			}
		}
		
		lci::barrier();
		s++;
	} //for size

	lci::free_comp(&sync);
	lci::barrier();
}

/** ===================================================================================
  * GET BANDWIDTH.
  * @brief	Get bandwidth tests; very similar to Put Bandwidth.
  * @param[out]	bw		Calculated bandwidth (MB/s).
==================================================================================== */
void get_bandwidth(std::array<double, MESSAGE_STEPS>& bw) {
	size_t s = 0;
	lci::comp_t sync = lci::alloc_counter(); //local completion handler counter
	size_t expected = 0;	//cumulative completions expected on sync
	
	lci::barrier();

	for(size_t size = MIN_MESSAGE_SIZE; size <= MAX_MESSAGE_SIZE;
			size *= MESSAGE_SIZE_INCR) {

		rma_buffer_t local(size * PAYLOAD_SIZE), remote(size * PAYLOAD_SIZE);
		memset(local.data(), 0, size * PAYLOAD_SIZE);

		size_t n_iters, n_skips;
		n_skips = get_skips(size);
		n_iters = get_iterations(size);

		if(lci::get_rank_me() == 1)
			memset(remote.data(), 'x', size * PAYLOAD_SIZE);
		if(lci::get_rank_me() == 0)
			memset(local.data(), 0, size * PAYLOAD_SIZE);
		lci::barrier();

		if(lci::get_rank_me() == 0) { //ORIGIN
			auto t_start = std::chrono::steady_clock::now();
			for(size_t i = 0; i < n_skips + n_iters; i++) {

				lci::status_t status;

				if(i == n_skips) t_start = std::chrono::steady_clock::now();

				//additional per-iter timer to match OMB.
				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}

				// --- Post & Wait ----------------------------------------------------
				for(size_t j = 0; j < PAYLOAD_SIZE; j++) {
					do {
						status = lci::post_get_x(1, (char*)local.data() + j*size, size,
												 sync, size*j, remote.rmr(1))
								   .mr(local.mr())();
						lci::progress();
					} while (status.is_retry());
					if(status.is_posted()) expected++;
				}

				//once PAYLOAD worth of messages sent, block until local completion
				while(expected > lci::counter_get(sync)) {
					lci::progress();
				}

				if(i >= n_skips) {
					auto t0 = std::chrono::steady_clock::now();
					(void)t0;
				}
				// --------------------------------------------------------------------

				if(i == VERIFY_ITER){
					const unsigned char* r = (const unsigned char*)local.data();
					for (size_t j = 0; j < PAYLOAD_SIZE; j++) {
						for (size_t k = 0; k < size; k++) {
							if (r[j * size + k] != 'x') {
								abort();
							}
						}
					}
				}
			} //for iter + warmup

			std::chrono::duration<double> total =
				std::chrono::steady_clock::now() - t_start;
			bw[s] = (size / 1e6 * n_iters * PAYLOAD_SIZE) / total.count();
		} //if rank 0

		lci::barrier();
		s++;
	} //for size

	lci::free_comp(&sync);
	lci::barrier();
}
/** ===================================================================================
  * MAIN.
==================================================================================== */
int main(int argc, char* argv[]) {
	int opt, test_opt;
	TEST test;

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
			test = TEST::PUT;
			break;
		case 1:
			test = TEST::GET;
			break;
		default:
			std::cerr << "Test unselected.\n";
			return 1;
	}

	lci::g_runtime_init();
	int rank = lci::get_rank_me();
	assert(lci::get_rank_n() == 2);

	std::array<double, MESSAGE_STEPS> bw;
	bw.fill(0);

	if(test == TEST::PUT) {
		put_bandwidth(bw);
	} else {
		get_bandwidth(bw);
	}

	lci::g_runtime_fina();

	if(rank == 0){
		std::cout << "BANDWIDTH TEST BANDWIDTH TEST IT'S A BANDWIDTH TEST. MB/s\n";
		pretty_print(bw, test, -1);
	}

	return 0;
}
