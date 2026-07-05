#include "exec/exec.h"
#include <iostream>
#include <iomanip>
#include <thread>

using namespace std;


void logProgress(
	const atomic<size_t>& completed_combinations,
	size_t total_combinations,
	const bool& logger_running,
	const chrono::high_resolution_clock::time_point& start_time
) {
	while (logger_running) {
		size_t current = completed_combinations.load();
		double percentage = (100.0 * current) / total_combinations;
		auto now = chrono::high_resolution_clock::now();
		auto elapsed = chrono::duration_cast<chrono::seconds>(now - start_time).count();
		cout << "\r";
		cout << "Progress: ";
		cout << current << "/" << total_combinations;
		cout << " (" << fixed << setprecision(2) << percentage << "%)";
		cout << " - Elapsed: " << elapsed << "s";
		cout << flush;
		this_thread::sleep_for(chrono::seconds(1));
	}
	cout << "\r";
	cout << "Progress: ";
	cout << total_combinations << "/" << total_combinations;
	cout << " (100.00%)";
	auto end = chrono::high_resolution_clock::now();
	auto total_time = chrono::duration_cast<chrono::seconds>(end - start_time).count();
	cout << " - Total time: " << total_time << "s" << endl;
}
