cmake_minimum_required(VERSION 3.12)	#LCI minimum CMAKE
project(LCI-RMA-MB LANGUAGES CXX)		#LCI is C++ interface

set(CMAKE_CXX_STANDARD 17)	#LCI minimum
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra)

find_package(LCI REQUIRED)

# set(LCI_PREFIX $ENV{HOME}/opt/lci2-ofi CACHE PATH "LCI install prefix")

# set(CMAKE_BUILD_RPATH "$ENV{HOME}/opt/lci2-ofi/lib;$ENV{HOME}/opt/libfabric/lib")

add_executable(lci_test
	latency.cpp
)
add_executable(lci_bw
	bandwidth.cpp
)
# target_include_directories(lci_test PRIVATE ${LCI_PREFIX}/include)
# target_link_directories(lci_test PRIVATE ${LCI_PREFIX}/lib)
# target_link_libraries(lci_test PRIVATE lci)

target_link_libraries(lci_test PRIVATE LCI::lci)
target_link_libraries(lci_bw PRIVATE LCI::lci)

