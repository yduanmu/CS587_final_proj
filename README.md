# CS587_final_proj

Final project for CS587 (UNM Advanced OS). Compares LCI and MPICH RMA for latency and instruction count.

<img src="dfee33359dc2dc69d55f497362eaced4.jpg" alt="Nervous gulp" width="300">

The LCI documentation is very non-extensive, unsurprising given that v2.0.0-beta.1 was released in 2025, and v2 proper only in October 2026. Besides the 2023 HPX paper, the 2025 v2 paper, and the short tutorial, the rest hasn't yet been written. (Additionally, the 2023 HPX paper uses v1.7, which uses a C interface and does not have support for remote completion other than `queue`.)

OMB uses `MPI_Wtime()` while the port uses `std::chrono::steady_clock::now()`. Overhead should be almost identical since they both use `clock_gettime(CLOCK_MONOTONIC)`?

## LCI Put Completion
Because checking `rcomp` (rank 1 acknowledges, sends message back to rank 0) is an extra overhead of a message that wasn't in OMB, I decided to use `lci::barrier()` instead. Note that this doesn't guarantee or measure remote completion, so it's a limitation of the project that **LCI Put** measures only local completion.
- Regarding guaranteeing remote completion: at each warm-up round 5, data is checked for arrival, so the data has likely arrived by the time rank 1 leaves the barrier.
- Regarding measuring remote completion: the round 5 check doesn't mean data arrived at the same time that rank 0 saw `done` or `posted sync`.

> [!IMPORTANT]
> Because LCI Put only measures local completion, the OMB put latency to test will be `run_put_with_flush_local` rather than `run_put_with_flush`. This matches OSHMPI's implementation of OSHMPI Put.

## LCI Get Completion
Unlike Put, local completion is sufficient for Get. Can use `MPI_Win_flush_local` for MPI RMA. For LCI, local completion defined with `done` or, more likely, `posted sync`.

## Test
OMB and LCI benchmarks both have a fixed warm-up iteration count of 200. Sweep 1B to 1MB. An issue with `ofi` where it hangs at 2MB for roughly 7 minutes, though shows less than a second of elapsed time, and back to a reasonable (similar to elapsed) time at 4MB.

The latency and bandwidth tests individually happened to be the only ones running on the node at start and end.

## Build, Compile, Run

### Hopper
Uses `gcc/13.2.0-4u2z` module for `mpich/4.1.2-whip` (netmod `ofi`) and `mpich/4.1.2-ucei` (netmod `ucx`).

```
Operating System: Rocky Linux 8.10 (Green Obsidian)
CPE OS Name: cpe:/o:rocky:rocky:8:GA
Kernel: Linux 4.18.0-553.191.1.el8_10.x86_64
Architecture: x86-64
CPU(s):              32
On-line CPU(s) list: 0-31
Thread(s) per core:  1
Core(s) per socket:  16
Socket(s):           2
NUMA node(s):        2
Vendor ID:           GenuineIntel
CPU family:          6
Model:               85
Model name:          Intel(R) Xeon(R) Gold 6226R CPU @ 2.90GHz
Stepping:            7
3b:00.0 Infiniband controller: Mellanox Technologies MT28908 Family [ConnectX-6]
libfabric: 1.20.1
libfabric api: 1.20
libibverbs-48.0-1.el8.x86_64
LCI: 2.0.0 (f54e1d863c409a74bf96bfefe0df5aef6ee55143)
```

Put path to libfabric in environment first: `LF=/opt/spack/opt/spack/linux-rocky8-cascadelake/gcc-13.2.0/libfabric-1.20.1-v3alwjpx6o5tm57vyqcud5qznjbjnqkf`.

### Moons
```
cmake -S . -B build -DLCI_DIR=$HOME/opt/lci2-ofi/lib/cmake
cd ../ && cmake --build build && cd build
$HOME/opt/lci2-ofi/bin/lcrun -n 2 ./lci_test -t 0
$HOME/opt/lci2-ofi/bin/lcrun -n 2 ./lci_bw -t 0
```

Requires in environment (placed within `~/.bashrc`):
```
export LCI_HOME=$HOME/opt/lci2-ofi
export PATH=$LCI_HOME/bin:$PATH
# export LD_LIBRARY_PATH=$LCI_HOME/lib:$LD_LIBRARY_PATH		#without libfabric path
export LD_LIBRARY_PATH=$LCI_HOME/lib:$HOME/opt/libfabric/lib:$LD_LIBRARY_PATH
export CMAKE_PREFIX_PATH=$LCI_HOME:$CMAKE_PREFIX_PATH
export LD_LIBRARY_PATH=$HOME/opt/lci2-ofi/lib:$HOME/opt/libfabric/lib:$LD_LIBRARY_PATH
export FI_PROVIDER=shm
```

Expected result for lcrun hello world:
```
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks$ cmake --build build
[100%] Built target lci_test
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks$ cd build
yduanmu@sycorax:~/CS587_final_proj/lci-micro-benchmarks/build$ $HOME/opt/lci2-ofi/bin/lcrun -n 2 ./lci_test
Hello world from rank 0 of 2 on sycorax
Hello world from rank 1 of 2 on sycorax
```

## MPI Window and what LCI does instead:
MPI exposes a window of memory using a collective call (`MPI_Win_*`) (all processes in the communicator or window group must call). RMA operations `MPI_Put` and `MPI_Get` specify rank and **relative memory displacement**, whereupon MPI runtime dereferences window pointer to convert it to **absolute virtual address**. $target\_displacement = window\_base + (target\_disp * disp\_unit)$.

In LCI, memory registration is optional for local communication buffers but mandatory for target remote RMA buffers.
- Target process *registers* local page-aligned memory buffer with LCI runtime using `lci::register_memory` to get `mr_t`. Call `lci::get_rmr(rmr)` to get handle `rmr_t`, which contains remote virtual addr + network access key `r_key` (used by NIC hardware). Send `rmr_t` handle to origin + buffer offset/addr.
- Origin process receives `rmr_t` handle and calls appropriate RMA operation, which LCI translates directly to RDMA read/write. Origin polls for completion w/ completion object.
- Once all remote accesses complete, *deregister* remote memory region.

Put (`post_put`) and Get (`post_get`) are syntactic sugar for `post_comm`, which takes target rank, local buffer, message size, and local completion object.


## LCI Put Completion Semantics
MPI RMA has **access epoch** (where RMA communication calls may be executed) and **exposure epoch** (target window exposed for RMA calls). **Active target synchronization** has the origin open access epoch and target open exposure epoch; **passive target synchronization** doesn't differentiate between access and exposure epochs.

In SHMEM, rather than active/passive target synchronization, there can be RMA operations with and without signal. LCI has no access epochs. Direct asynchronous communication is through `post_comm` with no specified remote completion. Direct synchronous communication simply specifies a remote completion object. Built-in object types are:
- `handler`: callback function pointers executed automatically upon local or remote completion.
- `queue`: lock-free MPMC queues (LCRQ or FAA).
- `counter`: atomic integer counters tracking completed operations.
- `synchronizer`: similar to `MPI_request` but can accept multiple signals before becoming ready. An atomic flag or, when expecting multiple signals, a fixed-size array protected by two atomic counters.
- `graph`: directed execution graphs similar to CUDA graphs. Enforce partial execution order and automatically trigger dependent operations when parent tasks complete.

OSHMPI depends on **passive-target synchronization** for standard Put/Get operations. `MPI_Win_lock_all` is called by all processes immediately after window creation. The RMA operations are `MPI_Put/Get` with `MPI_BYTE` datatype. `MPI_Win_flush_local` is used to ensure local completion, though nonblocking Put/Get skip this step. Global completion is ensured with `MPI_Win_flush_all`.
- Relevant OMB RMA is then `run_put_with_flush_local`. It should be noted that because LCI has no access epochs, lock/unlock/lock_all/unlock_all are no-ops.
- H1 specifies completion with `MPI_Win_flush`, but I've changed it to `MPI_Win_flush_local` to match OSHMPI completion semantics.


## Defining Benchmarks
Like OMB put latency, has 6 options (definitions from OMB README and explanations from Cornell Virtual Workshop):
- `run_put_with_lock` via `-s lock`: single-window lock with `MPI_Win_lock/unlock`. Origin obtains lock for target's window, starting both access and exposure epoch. The target creates a window. Once the origin has finished its communication calls, it releases the lock. The lock may be shared among many processes (`MPI_LOCK_SHARED`) or exclusive to one (`MPI_LOCK_EXCLUSIVE`), but either way, once a lock has been obtained and access/exposure epoch started, another exposure epoch cannot occur (should not be used with `MPI_Win_post`).
  - //
- `run_put_with_lock_all` via `-s lock_all`: all-window lock (start/end access epoch for all processes in window).
  - OMB uses `MPI_Win_lock_all/unlock_all` synchronization calls.
- `run_put_with_flush_local` via `-s flush_local`: only local completion.
  - OMB uses `MPI_Win_flush_local` synchronization call.
- `run_put_with_flush` via `-s flush`: remote and local completion.
  - OMB uses `MPI_Win_flush` synchronization call.

The below two are **active target synchronization**, not used in OSHMPI. So I won't be accounting for them.
- `run_put_with_fence` via `-s fence`: requires synchronization of entire communicator. Start and end of RMA epoch defined by all processes calling `MPI_Win-fence` active-target synchronization.
  - OMB uses `MPI_Win_fence`.
- `run_put_with_pscw` via `-s pscw`: full name **Post-Start-Complete-Wait**.  Can specify arbitrary group of processes, rather than all processes in the window. The origin's Start-Complete define beginning/end of access epoch, while the target's Post-Wait define an exposure epoch. Only begin RMA after Post; call to Complete doesn't return doesn't return until communication within access epoch finished.
  - OMB uses calls (`MPI_Win_post`, `MPI_Win_start`, `MPI_Win_complete`, `MPI_Win_wait`).

## Citation
- OMB README
- [Cornell Virtual Workshop: Fence Synchronization](https://cvw.cac.cornell.edu/mpionesided/synchronization-calls/fence-synchronization)
- [Cornell Virtual Workshop: Post-Start-Complete-Wait](https://cvw.cac.cornell.edu/mpionesided/synchronization-calls/post-start-complete-wait)
- [Cornell Virtual Workshop: Lock-Unlock](https://cvw.cac.cornell.edu/mpionesided/synchronization-calls/lock-unlock)
