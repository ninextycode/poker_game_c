#include <string>
#include <atomic>
#include <chrono>
#include <string>


int build_preflop_data_sp();
int build_preflop_data_mp();
int build_flop_data();
int build_flop_only_data_mp();
void merge_bin_dist_files(const std::string& folder, const std::string& output_name);

void logProgress(
	const std::atomic<size_t>& completed_combinations,
	size_t total_combinations,
	const bool& logger_running,
	const std::chrono::high_resolution_clock::time_point& start_time
);
