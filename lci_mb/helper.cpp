#include "helper.hpp"

size_t get_iterations(size_t size) {
	size_t iter_sizes[] = {1, LARGE_MESSAGE_SIZE};
	size_t iter_counts[] = {10000, 1000};
	if(size > iter_sizes[1]) {
		return iter_counts[1];
	}
	return iter_counts[0];
}

size_t get_skips(size_t size) {
	size_t skip_sizes[] = {1, LARGE_MESSAGE_SIZE};
	size_t skip_counts[] = {100, 10};
	if(size > skip_sizes[1]) {
		return skip_counts[1];
	}
	return skip_counts[0];
}

