#!/bin/bash
#SBATCH --job-name=lci-mb
#SBATCH --partition=debug
#SBATCH --nodes=2
#SBATCH --ntasks-per-node=1
#SBATCH --cpus-per-task=2
#SBATCH --mem=2G
#SBATCH --time=00:55:00
#SBATCH --output=lci-mb-%j.out

set -euo pipefail
LCI_ROOT="${LCI_ROOT:-$HOME/opt/lci-2.0.0}"
WORKDIR="$HOME/CS587_final_proj/lci_mb"

# ======================================================================================
# Latency
# ======================================================================================

# --------------------------------------------------------------------------------------
# LCI
# --------------------------------------------------------------------------------------
module purge
module load cmake
module load gcc/13.2.0-4u2z 
module list

echo "== Environment =="
echo "Nodes:    $SLURM_JOB_NODELIST"
echo "LCI_ROOT: $LCI_ROOT"
echo "g++:      $(g++ --version | head -1)"
echo "cmake:    $(cmake --version | head -1)"

mkdir -p "$WORKDIR" && cd "$WORKDIR"

echo "== Build =="
rm -rf build && mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release -DLCI_DIR="$LCI_ROOT/lib64/cmake"
make

echo "== Network =="
ldd ./hello_world | grep -Ei 'lci|lct|ibverbs|fabric|ucx' || echo "(no matches)"
echo "-- InfiniBand devices visible on this node:"
(ibv_devinfo -l 2>/dev/null || echo "ibv_devinfo not available")
echo "-- LCI install config (backend hints):"
grep -rEi 'ibv|ofi|backend' "$LCI_ROOT"/lib*/cmake/ 2>/dev/null | head -20 || true

echo "== Run (2 ranks, 1 per node) =="
srun --mpi=pmix -N 2 -n 2 ./lci_test -t 0	#Put
srun --mpi=pmix -N 2 -n 2 ./lci_test -t 1	#Get

# --------------------------------------------------------------------------------------
# MPICH whip
# --------------------------------------------------------------------------------------
module purge
module load gcc/13.2.0-4u2z 
module load mpich/4.1.2-whip
module list

echo "== Environment =="
echo "Nodes:    $SLURM_JOB_NODELIST"
echo "g++:      $(g++ --version | head -1)"

mkdir -p "$WORKDIR" && cd "$WORKDIR"

echo "== Network =="
mpichversion | grep -Ei 'device|netmod'
ldd ~/opt/omb-7.5.3-ofi/libexec/osu-micro-benchmarks/mpi/one-sided/osu_put_latency | grep -Ei 'mpi|fabric|ucx|not found'
which mpicc && gcc --version | head -1
mpichversion | grep -Ei 'device|netmod'

echo "== Run (2 ranks, 1 per node) =="
cd ~/opt/omb-7.5.3-ofi/libexec/osu-micro-benchmarks/mpi/one-sided/
srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 ./osu_put_latency -s flush_local -m 1:1048576

# --------------------------------------------------------------------------------------
# MPICH ucei
# --------------------------------------------------------------------------------------
module purge
module load gcc/13.2.0-4u2z 
module load mpich/4.1.2-ucei
module list

echo "== Environment =="
echo "Nodes:    $SLURM_JOB_NODELIST"
echo "g++:      $(g++ --version | head -1)"

mkdir -p "$WORKDIR" && cd "$WORKDIR"

echo "== Network =="
mpichversion | grep -Ei 'device|netmod'
ldd ~/opt/omb-7.5.3-ucx/libexec/osu-micro-benchmarks/mpi/one-sided/osu_put_latency | grep -Ei 'mpi|fabric|ucx|not found'
which mpicc && gcc --version | head -1
mpichversion | grep -Ei 'device|netmod'

echo "== Run (2 ranks, 1 per node) =="
cd ~/opt/omb-7.5.3-ucx/libexec/osu-micro-benchmarks/mpi/one-sided/
srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 ./osu_put_latency -s flush_local -m 1:1048576


# ======================================================================================
# Instruction counting
# ======================================================================================
