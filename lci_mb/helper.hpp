#pragma once
#include <unistd.h>

#define LARGE_MESSAGE_SIZE 8192	//8KB

/** ===================================================================================
 * @brief	Number of timed repetitions. From 1B – 8KB, 10,000x. Over 8KB, 1,000x.
 * @param	size	Size of message.
 * @return	Number of iterations.
==================================================================================== */
size_t get_iterations(size_t size);

/** ===================================================================================
 * @brief	Number of untimed warm-ups. From 1B – 8KB, 100x. Over 8KB, 10x.
 * @param	size	Size of message.
 * @return	Number of warm-ups.
==================================================================================== */
size_t get_skips(size_t size);

