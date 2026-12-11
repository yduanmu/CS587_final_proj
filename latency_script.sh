#!/bin/bash
#SBATCH --job-name=lci-mb
#SBATCH --partition=debug
#SBATCH --nodes=2
#SBATCH --ntasks-per-node=1
#SBATCH --cpus-per-task=2
#SBATCH --mem=2G
#SBATCH --time=00:30:00
#SBATCH --output=latency_tests-%j.out

set -euo pipefail

LCI_ROOT="${LCI_ROOT:-$HOME/opt/lci-2.0.0}"
WORKDIR="$HOME/CS587_final_proj/lci_mb/"
OMB_OFI="$HOME/opt/omb-7.5.3-ofi/libexec/osu-micro-benchmarks/mpi/one-sided"
OMB_UCX="$HOME/opt/omb-7.5.3-ucx/libexec/osu-micro-benchmarks/mpi/one-sided"

TRIALS=12
RESULTS="$WORKDIR/results/$SLURM_JOB_ID"
OMB_FLAGS="-s flush_local -m 1:1048576 -x 200"
# OMB_FLAGS_IC8="-s flush_local -m 8 -i 5000 -x 200"
# OMB_FLAGS_IC4="-s flush_local -m 4096 -i 5000 -x 200"
# OMB_FLAGS_IC1="-s flush_local -m 1048576 -i 5000 -x 200"

CONFIGS=(lci whip ucei)

mkdir -p "$WORKDIR" "$RESULTS"

# --------------------------------------------------------------------------------------
# Helper runs one command once, prints output to appropriate file.
# --------------------------------------------------------------------------------------
run_one() {
	local label=$1 t=$2; shift 2
	echo "--- ${label}: trial ${t}/${TRIALS} at $(date +%T) ---"
	"$@" 2>&1 | tee "$RESULTS/${label}_t${t}.txt"
}

# --------------------------------------------------------------------------------------
# LCI build and run.
# --------------------------------------------------------------------------------------
build-lci() (
	module purge
	module load cmake
	module load gcc/13.2.0-4u2z
	export CMAKE_PREFIX_PATH="$LCI_ROOT:${CMAKE_PREFIX_PATH:-}"

	echo "------ LCI build ------"
	echo "Nodes:    $SLURM_JOB_NODELIST"
	echo "LCI_ROOT: $LCI_ROOT"
	echo "g++:      $(g++ --version | head -1)"
	echo "cmake:    $(cmake --version | head -1)"

	cd "$WORKDIR"
	rm -rf build && mkdir build && cd build
	cmake .. -DCMAKE_BUILD_TYPE=Release -DLCI_DIR="$LCI_ROOT/lib64/cmake"
	make

	echo "------ LCI network check ------"
	export LD_LIBRARY_PATH="$LCI_ROOT/lib:$LCI_ROOT/lib64:${LD_LIBRARY_PATH:-}"
	ldd ./lci_test | grep -Ei 'lci|lct|ibverbs|fabric|ucx' || echo "(no matches)"
	(ibv_devinfo -l 2>/dev/null || echo "ibv_devinfo not available")
	grep -rEi 'ibv|ofi|backend' "$LCI_ROOT"/lib*/cmake/ 2>/dev/null | head -20 || true
)

run-lci() (
	local_t=$1
	module purge
	module load gcc/13.2.0-4u2z
	export LD_LIBRARY_PATH="$LCI_ROOT/lib:$LCI_ROOT/lib64:${LD_LIBRARY_PATH:-}"
	cd "$WORKDIR/build"
	if [ "$local_t" = 1 ]; then module list; fi

	run_one lci_put "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 ./lci_test -t 0
	run_one lci_get "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 ./lci_test -t 1
)

# --------------------------------------------------------------------------------------
# MPICH whip (ch4:ofi)
# --------------------------------------------------------------------------------------
run-whip() (
	local_t=$1
	module purge
	module load gcc/13.2.0-4u2z
	module load mpich/4.1.2-whip

	mpichversion | grep -q 'ch4:ofi' || { echo "ERROR: whip is not ch4:ofi"; exit 1; }
	if [ "$local_t" = 1 ]; then
		module list
		mpichversion | grep -Ei 'device|netmod' || true
		ldd "$OMB_OFI/osu_put_latency" | grep -Ei 'mpi|fabric|ucx|not found' || true
	fi

	run_one whip_put "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 \
		"$OMB_OFI/osu_put_latency" $OMB_FLAGS
	run_one whip_get "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 \
		"$OMB_OFI/osu_get_latency" $OMB_FLAGS
)

# --------------------------------------------------------------------------------------
# MPICH ucei (ch4:ucx)
# --------------------------------------------------------------------------------------
run-ucei() (
	local_t=$1
	module purge
	module load gcc/13.2.0-4u2z
	module load mpich/4.1.2-ucei

	mpichversion | grep -q 'ch4:ucx' || { echo "ERROR: ucei is not ch4:ucx"; exit 1; }
	if [ "$local_t" = 1 ]; then
		module list
		mpichversion | grep -Ei 'device|netmod' || true
		ldd "$OMB_UCX/osu_put_latency" | grep -Ei 'mpi|fabric|ucx|not found' || true
	fi

	run_one ucei_put "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 \
		"$OMB_UCX/osu_put_latency" $OMB_FLAGS
	run_one ucei_get "$local_t" srun --mpi=pmix --cpu-bind=cores -N 2 -n 2 \
		"$OMB_UCX/osu_get_latency" $OMB_FLAGS
)

# --------------------------------------------------------------------------------------
# Main. Build LCI once, then rotate running configs starting from (lci, whip, ucei).
# --------------------------------------------------------------------------------------
build-lci

# latency
for t in $(seq 1 "$TRIALS"); do
	k=$(( (t - 1) % ${#CONFIGS[@]} ))
	order=("${CONFIGS[@]:k}" "${CONFIGS[@]:0:k}")
	echo "=== Trial $t order: ${order[*]} ===" | tee -a "$RESULTS/order.txt"
	for c in "${order[@]}"; do
		"run-$c" "$t"
	done
done

# instruction counting

echo "Run success."

