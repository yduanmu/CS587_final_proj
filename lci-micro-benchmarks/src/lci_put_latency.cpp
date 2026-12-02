#include <iostream>
#include <unistd.h>
#include "lci.hpp"

int main(int argc, char** args)
{
	char hostname[64];
	gethostname(hostname, 64);
	lci::g_runtime_init();
	std::cout << "Hello world from rank " << lci::get_rank_me() << " of "
			<< lci::get_rank_n() << " on " << hostname << std::endl;
	lci::g_runtime_fina();
	return 0;
}
