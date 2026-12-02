# CS587_final_proj

```
cmake -S . -B build -DLCI_DIR=$HOME/opt/lci2-ofi/lib/cmake
cmake --build build
cd build
$HOME/opt/lci2-ofi/bin/lcrun -n 2 ./lci_test
```

Expected result for lcrun hello world (outside of NVIM!):
```
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks$ cmake --build build
[100%] Built target lci_test
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks$ cd build
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks/build$ $HOME/opt/lci2-ofi/bin/lcrun -n 2 ./lci_test
Hello world from rank 0 of 2 on sycorax
Hello world from rank 1 of 2 on sycorax
```

Final project for CS587 (UNM Advanced OS). Compares LCI and MPICH RMA for instruction count, latency, and bandwidth.
