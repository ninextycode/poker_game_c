#include "exec/exec.h"


using namespace std;


int main(int argc, char** argv) {
	merge_bin_dist_files(
        "/media/maxim/My Passport/poker_data/combinations_dist/preflop/",
        "merged_dist.bin"
    );
    
    return 0;
}