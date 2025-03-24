#include <iostream>
#include <vector>
#include <string>

using namespace std;


int main() {
    vector<string> v0 = {"a", "b", "c"};
    vector<string> v1 = v0;
    
    for (size_t i = 0; i < v0.size(); ++i) {
        cout << v0[i] << " " << v1[i] << " " << endl;
    }
    
    vector<string> v2 = move(v0);

    cout << "move" << endl;
    for (size_t i = 0; i < v2.size(); ++i) {
        cout << v2[i] << endl;
    }

    return 0;
}