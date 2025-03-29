#include <iostream>
#include <vector>
#include <string>

using namespace std;

class Base {
public:
    virtual void hello() const {
        cout << "Base" << endl;
    }
    
    virtual ~Base() {}  // Virtual destructor for proper cleanup
};

class Subclass : public Base {
public:
    void hello() const override {
        cout << "Subclass" << endl;
    }
};

void greet(Base b) {
    b.hello();
}


int main() {
    Base b;
    Subclass s;
    greet(b);
    greet(s);
    return 0;
}